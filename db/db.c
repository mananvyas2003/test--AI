#include "db.h"
#include "sqlite3.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct DB {
  sqlite3 *handle;
};

/* SQL statements — given to you, these are facts about your schema,
   not something you need to derive. Your job is the control flow
   around them. */
static const char *SQL_CREATE_TABLE = "CREATE TABLE IF NOT EXISTS Parts ("
                                      "id INTEGER PRIMARY KEY AUTOINCREMENT, "
                                      "mpn TEXT UNIQUE NOT NULL, "
                                      "type INTEGER NOT NULL, "
                                      "value REAL NOT NULL, "
                                      "package TEXT NOT NULL);";

static const char *SQL_CREATE_INDEX =
    "CREATE INDEX IF NOT EXISTS idx_parts_type_value ON Parts(type, value);";

static const char *SQL_CREATE_FAB_TABLE =
    "CREATE TABLE IF NOT EXISTS FabRules ("
    "id INTEGER PRIMARY KEY AUTOINCREMENT, "
    "fab_name TEXT UNIQUE NOT NULL, "
    "layer_count INTEGER NOT NULL, "
    "min_trace_width_mm REAL NOT NULL, "
    "min_clearance_mm REAL NOT NULL, "
    "min_drill_mm REAL NOT NULL, "
    "min_annular_ring_mm REAL NOT NULL);";

static const char *SQL_PRAGMA_WAL = "PRAGMA journal_mode = WAL;";
static const char *SQL_PRAGMA_SYNC = "PRAGMA synchronous = NORMAL;";

static const char *SQL_ENABLE_FOREIGN_KEYS = "PRAGMA foreign_keys = ON;";

static const char *SQL_CREATE_TOPOLOGIES =
    "CREATE TABLE IF NOT EXISTS Topologies ("
    "    id          INTEGER PRIMARY KEY AUTOINCREMENT,"
    "    name        TEXT UNIQUE NOT NULL,"
    "    description TEXT,"
    "    category    TEXT"
    ");";

static const char *SQL_CREATE_TOPOLOGY_COMPONENTS =
    "CREATE TABLE IF NOT EXISTS TopologyComponents ("
    "    id           INTEGER PRIMARY KEY AUTOINCREMENT,"
    "    topology_id  INTEGER NOT NULL,"
    "    role_name    TEXT NOT NULL,"
    "    part_type    INTEGER NOT NULL,"
    "    quantity     INTEGER NOT NULL DEFAULT 1,"
    "    FOREIGN KEY (topology_id) REFERENCES Topologies(id) ON DELETE CASCADE"
    ");";

static const char *SQL_CREATE_TOPOLOGY_NODES =
    "CREATE TABLE IF NOT EXISTS TopologyNodes ("
    "    id          INTEGER PRIMARY KEY AUTOINCREMENT,"
    "    topology_id INTEGER NOT NULL,"
    "    node_name   TEXT NOT NULL,"
    "    FOREIGN KEY (topology_id) REFERENCES Topologies(id) ON DELETE CASCADE"
    ");";

static const char *SQL_CREATE_TOPOLOGY_CONNECTIONS =
    "CREATE TABLE IF NOT EXISTS TopologyConnections ("
    "    id           INTEGER PRIMARY KEY AUTOINCREMENT,"
    "    component_id INTEGER NOT NULL,"
    "    pin_name     TEXT NOT NULL,"
    "    node_id      INTEGER NOT NULL,"
    "    FOREIGN KEY (component_id) REFERENCES TopologyComponents(id) ON "
    "DELETE CASCADE,"
    "    FOREIGN KEY (node_id) REFERENCES TopologyNodes(id) ON DELETE CASCADE"
    ");";

double Tolerance_ToPercentage(ToleranceClass tolerance) {
  switch (tolerance) {
  case TOLERANCE_E192:
    return 0.5;
  case TOLERANCE_E96:
    return 1.0;
  case TOLERANCE_E48:
    return 2.0;
  case TOLERANCE_E24:
    return 5.0;
  case TOLERANCE_E12:
    return 10.0;

  default:
    return 5.0;
  }
}

DBResult DB_BeginTransaction(DB *db) {
  if (!db || !db->handle) {
    fprintf(stderr, "[DB_BeginTransaction ERROR]: Invalid NULL argument.\n");
    return DB_ERROR;
  }
  char *err_msg = NULL;
  int rc = sqlite3_exec(db->handle, "BEGIN TRANSACTION;", NULL, NULL, &err_msg);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "[DB_BeginTransaction ERROR]: %s\n",
            err_msg ? err_msg : "Unknown");
    if (err_msg)
      sqlite3_free(err_msg);
    return DB_ERROR;
  }
  return DB_OK; /* Ensure this matches your DBResult enum (e.g. DB_OK) */
}

DBResult DB_CommitTransaction(DB *db) {
  if (!db || !db->handle) {
    fprintf(stderr, "[DB_CommitTransaction ERROR]: Invalid NULL argument.\n");
    return DB_ERROR;
  }
  char *err_msg = NULL;
  int rc = sqlite3_exec(db->handle, "COMMIT;", NULL, NULL, &err_msg);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "[DB_CommitTransaction ERROR]: %s\n",
            err_msg ? err_msg : "Unknown");
    if (err_msg)
      sqlite3_free(err_msg);
    return DB_ERROR;
  }
  return DB_OK;
}

DBResult DB_RollbackTransaction(DB *db) {
  if (!db || !db->handle) {
    return DB_ERROR;
  }
  char *err_msg = NULL;
  sqlite3_exec(db->handle, "ROLLBACK;", NULL, NULL, &err_msg);
  if (err_msg)
    sqlite3_free(err_msg);
  return DB_OK;
}

DB *DB_open(const char *filename) {
  DB *db = (DB *)malloc(sizeof(DB));
  if (!db) {
    fprintf(
        stderr,
        "[DB_open ERROR]: Failed to allocate memory for DB handle wrapper.\n");
    return NULL;
  }

  db->handle = NULL;

  int rc = sqlite3_open(filename, &db->handle);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "[DB_open ERROR]: sqlite3_open failed for '%s': %s\n",
            (filename && filename[0] != '\0') ? filename : ":memory:",
            db->handle ? sqlite3_errmsg(db->handle) : "Unknown Error");

    if (db->handle) {
      sqlite3_close(db->handle);
    }
    free(db);
    return NULL;
  }

  char *err_msg = NULL;

  /* --- NON-FATAL PRAGMAS --- */
  rc = sqlite3_exec(db->handle, SQL_PRAGMA_WAL, NULL, NULL, &err_msg);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "[DB_open WARNING]: Failed to enable WAL mode: %s\n",
            err_msg ? err_msg : "Unknown");
    if (err_msg) {
      sqlite3_free(err_msg);
      err_msg = NULL;
    }
  }

  rc = sqlite3_exec(db->handle, SQL_PRAGMA_SYNC, NULL, NULL, &err_msg);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "[DB_open WARNING]: Failed to set synchronous NORMAL: %s\n",
            err_msg ? err_msg : "Unknown");
    if (err_msg) {
      sqlite3_free(err_msg);
      err_msg = NULL;
    }
  }

  /* --- FATAL SCHEMA SETUP --- */

  /* 1. Enable Foreign Keys (Must happen before table use) */
  rc = sqlite3_exec(db->handle, SQL_ENABLE_FOREIGN_KEYS, NULL, NULL, &err_msg);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "[DB_open FATAL]: Failed to enable foreign keys: %s\n",
            err_msg ? err_msg : "Unknown");
    goto fatal_cleanup;
  }

  /* 2. Parts Table */
  rc = sqlite3_exec(db->handle, SQL_CREATE_TABLE, NULL, NULL, &err_msg);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "[DB_open FATAL]: Parts table creation failed: %s\n",
            err_msg ? err_msg : "Unknown");
    goto fatal_cleanup;
  }

  /* 3. FabRules Table */
  rc = sqlite3_exec(db->handle, SQL_CREATE_FAB_TABLE, NULL, NULL, &err_msg);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "[DB_open FATAL]: FabRules table creation failed: %s\n",
            err_msg ? err_msg : "Unknown");
    goto fatal_cleanup;
  }

  /* 4. Topologies Root Table */
  rc = sqlite3_exec(db->handle, SQL_CREATE_TOPOLOGIES, NULL, NULL, &err_msg);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "[DB_open FATAL]: Topologies table creation failed: %s\n",
            err_msg ? err_msg : "Unknown");
    goto fatal_cleanup;
  }

  /* 5. Topology Components (Depends on Topologies) */
  rc = sqlite3_exec(db->handle, SQL_CREATE_TOPOLOGY_COMPONENTS, NULL, NULL,
                    &err_msg);
  if (rc != SQLITE_OK) {
    fprintf(stderr,
            "[DB_open FATAL]: TopologyComponents table creation failed: %s\n",
            err_msg ? err_msg : "Unknown");
    goto fatal_cleanup;
  }

  /* 6. Topology Nodes (Depends on Topologies) */
  rc =
      sqlite3_exec(db->handle, SQL_CREATE_TOPOLOGY_NODES, NULL, NULL, &err_msg);
  if (rc != SQLITE_OK) {
    fprintf(stderr,
            "[DB_open FATAL]: TopologyNodes table creation failed: %s\n",
            err_msg ? err_msg : "Unknown");
    goto fatal_cleanup;
  }

  /* 7. Topology Connections (Depends on Components and Nodes) */
  rc = sqlite3_exec(db->handle, SQL_CREATE_TOPOLOGY_CONNECTIONS, NULL, NULL,
                    &err_msg);
  if (rc != SQLITE_OK) {
    fprintf(stderr,
            "[DB_open FATAL]: TopologyConnections table creation failed: %s\n",
            err_msg ? err_msg : "Unknown");
    goto fatal_cleanup;
  }

  /* --- NON-FATAL INDEX CREATION --- */
  rc = sqlite3_exec(db->handle, SQL_CREATE_INDEX, NULL, NULL, &err_msg);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "[DB_open WARNING]: MPN index creation failed: %s\n",
            err_msg ? err_msg : "Unknown");
    if (err_msg) {
      sqlite3_free(err_msg);
      err_msg = NULL;
    }
  }

  return db;

fatal_cleanup:
  if (err_msg)
    sqlite3_free(err_msg);
  if (db->handle)
    sqlite3_close(db->handle);
  free(db);
  return NULL;
}

DBResult DB_InsertPart(DB *db, const char *mpn, PartTypes type, double value,
                       const char *package, int64_t *out_id) {
  /* Guard against NULL database handles or required text pointers upfront
   * (checking db->handle safely after verifying db != NULL). */
  if (!db || !db->handle || !mpn || !package) {
    fprintf(stderr, "[DB_InsertPart ERROR]: Invalid NULL argument provided.\n");
    return DB_ERROR;
  }

  const char *sql =
      "INSERT INTO Parts (mpn, type, value, package) VALUES (?, ?, ?, ?);";
  sqlite3_stmt *stmt = NULL;

  /* Prepare SQL statement into bytecode */
  int rc = sqlite3_prepare_v2(db->handle, sql, -1, &stmt, NULL);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "[DB_InsertPart ERROR]: Prepare failed: %s\n",
            sqlite3_errmsg(db->handle));
    return DB_ERROR;
  }

  DBResult result = DB_ERROR;

  /* Bind parameters (1-indexed matching SQLite columns:
   * 1: mpn (TEXT), 2: type (INTEGER), 3: value (REAL), 4: package (TEXT)) */
  if (sqlite3_bind_text(stmt, 1, mpn, -1, SQLITE_TRANSIENT) != SQLITE_OK ||
      sqlite3_bind_int(stmt, 2, (int)type) != SQLITE_OK ||
      sqlite3_bind_double(stmt, 3, value) != SQLITE_OK ||
      sqlite3_bind_text(stmt, 4, package, -1, SQLITE_TRANSIENT) != SQLITE_OK) {

    fprintf(stderr, "[DB_InsertPart ERROR]: Parameter binding failed: %s\n",
            sqlite3_errmsg(db->handle));
    goto cleanup;
  }

  /* Execute the statement step */
  rc = sqlite3_step(stmt);

  /* Flattened, sibling outcome decision tree */
  if (rc == SQLITE_DONE) {
    result = DB_OK;
    if (out_id) {
      *out_id = (int64_t)sqlite3_last_insert_rowid(db->handle);
    }
  } else if (rc == SQLITE_CONSTRAINT) {
    fprintf(
        stderr,
        "[DB_InsertPart WARNING]: Constraint violation (Duplicate MPN): %s\n",
        sqlite3_errmsg(db->handle));
    result = DB_DUPLICATE;
  } else {
    fprintf(stderr, "[DB_InsertPart ERROR]: Step execution failed (%d): %s\n",
            rc, sqlite3_errmsg(db->handle));
    result = DB_ERROR;
  }

cleanup:
  /* Guaranteed single point of statement finalization and resource cleanup */
  sqlite3_finalize(stmt);
  return result;
}

DBResult DB_FindClosestPart(DB *db, PartTypes type, double targetValue,
                            const char *package, ToleranceClass tolerance,
                            DBPart *out_part) {

  /* Guard against NULL pointers */
  if (!db || !db->handle || !package || !out_part) {
    fprintf(stderr, "[DB_FindClosestPart ERROR]: Invalid NULL argument.\n");
    return DB_ERROR;
  }

  double tolerancePercentage = Tolerance_ToPercentage(tolerance);
  double window = targetValue * (tolerancePercentage / 100.0);
  double lowerBound = targetValue - window;
  double upperBound = targetValue + window;

  /* UPDATED: We must SELECT the exact four columns we want to fill the struct
   */
  const char *sql = "SELECT mpn, type, value, package FROM Parts "
                    "WHERE type = ? "
                    "AND package = ? "
                    "AND value BETWEEN ? AND ? "
                    "ORDER BY ABS(value - ?) "
                    "LIMIT 1;";

  sqlite3_stmt *stmt = NULL;

  int rc = sqlite3_prepare_v2(db->handle, sql, -1, &stmt, NULL);
  if (rc != SQLITE_OK) {
    fprintf(stderr, "[DB_FindClosestPart ERROR]: Prepare failed: %s\n",
            sqlite3_errmsg(db->handle));
    return DB_ERROR;
  }

  /* Renamed from 'result' to 'status' to avoid colliding with the out_part
   * pointer */
  DBResult status = DB_ERROR;

  if (sqlite3_bind_int(stmt, 1, (int)type) != SQLITE_OK ||
      sqlite3_bind_text(stmt, 2, package, -1, SQLITE_TRANSIENT) != SQLITE_OK ||
      sqlite3_bind_double(stmt, 3, lowerBound) != SQLITE_OK ||
      sqlite3_bind_double(stmt, 4, upperBound) != SQLITE_OK ||
      sqlite3_bind_double(stmt, 5, targetValue) != SQLITE_OK) {

    fprintf(stderr,
            "[DB_FindClosestPart ERROR]: Parameter binding failed: %s\n",
            sqlite3_errmsg(db->handle));
    goto cleanup;
  }

  /* STEP 1: Execute the query */
  rc = sqlite3_step(stmt);

  /* STEP 2: Process the outcome */
  if (rc == SQLITE_ROW) {
    /* We found a match. Extract the 4 columns exactly in the order we SELECTed
     * them. */

    /* Col 0: mpn (String) */
    strncpy(out_part->mpn, (const char *)sqlite3_column_text(stmt, 0),
            sizeof(out_part->mpn) - 1);
    out_part->mpn[sizeof(out_part->mpn) - 1] = '\0';

    /* Col 1: type (Integer -> Cast to Enum) */
    out_part->type = (PartTypes)sqlite3_column_int(stmt, 1);

    /* Col 2: value (Double) */
    out_part->value = sqlite3_column_double(stmt, 2);

    /* Col 3: package (String) */
    strncpy(out_part->package, (const char *)sqlite3_column_text(stmt, 3),
            sizeof(out_part->package) - 1);
    out_part->package[sizeof(out_part->package) - 1] = '\0';

    status = DB_OK;

  } else if (rc == SQLITE_DONE) {
    /* Query succeeded, but 0 rows matched the criteria. */
    status = DB_NOT_FOUND;
  } else {
    /* Fatal error during execution */
    fprintf(stderr,
            "[DB_FindClosestPart ERROR]: Step execution failed (%d): %s\n", rc,
            sqlite3_errmsg(db->handle));
    status = DB_ERROR;
  }

cleanup:
  sqlite3_finalize(stmt);
  return status;
}

DBResult DB_InsertFabRule(DB *db, const char *fab_name, int layer_count,
                          double min_trace, double min_clearance,
                          double min_drill, double min_annular,
                          int64_t *out_id) {
  if (!db || !db->handle || !fab_name) {
    fprintf(stderr, "[DB_InsertFabRule ERROR]: Invalid NULL argument.\n");
    return DB_ERROR;
  }

  const char *sql =
      "INSERT INTO FabRules (fab_name, layer_count, min_trace_width_mm, "
      "min_clearance_mm, min_drill_mm, min_annular_ring_mm) "
      "VALUES (?, ?, ?, ?, ?, ?);";
  sqlite3_stmt *stmt = NULL;

  if (sqlite3_prepare_v2(db->handle, sql, -1, &stmt, NULL) != SQLITE_OK) {
    fprintf(stderr, "[DB_InsertFabRule ERROR]: Prepare failed: %s\n",
            sqlite3_errmsg(db->handle));
    return DB_ERROR;
  }

  DBResult result = DB_ERROR;

  /* Bind parameters. Note the SQLITE_TRANSIENT flag on the string! */
  if (sqlite3_bind_text(stmt, 1, fab_name, -1, SQLITE_TRANSIENT) != SQLITE_OK ||
      sqlite3_bind_int(stmt, 2, layer_count) != SQLITE_OK ||
      sqlite3_bind_double(stmt, 3, min_trace) != SQLITE_OK ||
      sqlite3_bind_double(stmt, 4, min_clearance) != SQLITE_OK ||
      sqlite3_bind_double(stmt, 5, min_drill) != SQLITE_OK ||
      sqlite3_bind_double(stmt, 6, min_annular) != SQLITE_OK) {

    fprintf(stderr, "[DB_InsertFabRule ERROR]: Bind failed: %s\n",
            sqlite3_errmsg(db->handle));
    goto cleanup;
  }

  int rc = sqlite3_step(stmt);

  if (rc == SQLITE_DONE) {
    result = DB_OK;
    if (out_id) {
      *out_id = (int64_t)sqlite3_last_insert_rowid(db->handle);
    }
  } else if (rc == SQLITE_CONSTRAINT) {
    /* Drill down into the specific constraint failure */
    int ext_rc = sqlite3_extended_errcode(db->handle);

    if (ext_rc == SQLITE_CONSTRAINT_UNIQUE) {
      fprintf(stderr, "[DB_InsertFabRule WARNING]: Duplicate fab_name: %s\n",
              sqlite3_errmsg(db->handle));
      result = DB_DUPLICATE;
    } else {
      fprintf(stderr,
              "[DB_InsertFabRule ERROR]: Constraint violation (Extended Code "
              "%d): %s\n",
              ext_rc, sqlite3_errmsg(db->handle));
      result = DB_ERROR;
    }
  } else {
    fprintf(stderr, "[DB_InsertFabRule ERROR]: Execution failed (%d): %s\n", rc,
            sqlite3_errmsg(db->handle));
  }

cleanup:
  sqlite3_finalize(stmt);
  return result;
}

DBResult DB_GetFabRule(DB *db, const char *fab_name, FabRule *out_rule) {
  if (!db || !db->handle || !fab_name || !out_rule) {
    fprintf(stderr, "[DB_GetFabRule ERROR]: Invalid NULL argument.\n");
    return DB_ERROR;
  }

  const char *sql = "SELECT layer_count, min_trace_width_mm, min_clearance_mm, "
                    "min_drill_mm, min_annular_ring_mm FROM FabRules "
                    "WHERE fab_name = ? LIMIT 1;";
  sqlite3_stmt *stmt = NULL;

  if (sqlite3_prepare_v2(db->handle, sql, -1, &stmt, NULL) != SQLITE_OK) {
    return DB_ERROR;
  }

  DBResult status = DB_ERROR;

  if (sqlite3_bind_text(stmt, 1, fab_name, -1, SQLITE_TRANSIENT) != SQLITE_OK) {
    goto cleanup;
  }

  /* Execute the statement step */
  int rc = sqlite3_step(stmt);

  if (rc == SQLITE_ROW) {
    /* 1. Safely copy the query param into our output struct */
    strncpy(out_rule->fab_name, fab_name, sizeof(out_rule->fab_name) - 1);
    out_rule->fab_name[sizeof(out_rule->fab_name) - 1] = '\0';

    /* 2. Extract numeric columns (Indices 0 to 4 based on SELECT statement) */
    out_rule->layer_count = sqlite3_column_int(stmt, 0);
    out_rule->min_trace_width_mm = sqlite3_column_double(stmt, 1);
    out_rule->min_clearance_mm = sqlite3_column_double(stmt, 2);
    out_rule->min_drill_mm = sqlite3_column_double(stmt, 3);
    out_rule->min_annular_ring_mm = sqlite3_column_double(stmt, 4);

    status = DB_OK;
  } else if (rc == SQLITE_DONE) {
    status = DB_NOT_FOUND;
  } else {
    fprintf(stderr, "[DB_GetFabRule ERROR]: Step execution failed (%d): %s\n",
            rc, sqlite3_errmsg(db->handle));
    status = DB_ERROR;
  }

cleanup:
  sqlite3_finalize(stmt);
  return status;
}

void *DB_RawHandle(DB *db) { return (db && db->handle) ? (void *)db->handle : NULL; }

void DB_close(DB *db) {
  if (!db)
    return;

  if (db->handle) {
    /* Force WAL pages to flush completely into the main database file */
    char *err_msg = NULL;
    int rc = sqlite3_exec(db->handle, "PRAGMA wal_checkpoint(TRUNCATE);", NULL,
                          NULL, &err_msg);
    if (rc != SQLITE_OK) {
      fprintf(stderr, "[DB_close WARNING]: WAL checkpoint failed: %s\n",
              err_msg ? err_msg : "Unknown Error");
      if (err_msg)
        sqlite3_free(err_msg);
    }

    /* Attempt to close the SQLite connection */
    rc = sqlite3_close(db->handle);
    if (rc == SQLITE_BUSY) {
      fprintf(stderr, "[DB_close ERROR]: sqlite3_close returned SQLITE_BUSY! "
                      "Unfinalized statements exist.\n");
    }
  }

  free(db);
}
