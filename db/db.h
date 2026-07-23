#pragma once

/* Standard C header for exact-width integer types (int64_t, uint32_t, etc.) */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct DB DB;

typedef enum { DB_OK = 0, DB_ERROR, DB_NOT_FOUND, DB_DUPLICATE } DBResult;

typedef enum {
  PART_RESISTOR = 0,
  PART_CAPACITOR,
  PART_INDUCTOR,
  PART_DIODE,
  PART_TRANSISTOR,
  PART_IC,
  PART_CONNECTOR,
  PART_OTHER
} PartTypes;

typedef enum {
  TOLERANCE_E192 = 0,
  TOLERANCE_E96,
  TOLERANCE_E48,
  TOLERANCE_E24,
  TOLERANCE_E12

} ToleranceClass;

typedef struct {
  char mpn[64];
  PartTypes type;
  double value;
  char package[32];

} DBPart;

typedef struct {

  char fab_name[64];
  int layer_count;
  double min_trace_width_mm;
  double min_clearance_mm;
  double min_drill_mm;
  double min_annular_ring_mm;
} FabRule;

DB *DB_open(const char *filename);
void DB_close(DB *db);

/* Exposes the underlying sqlite3* handle (as void*) so higher-level C++ code
   can operate on the Topology* tables defined in this schema. Returns NULL on
   an invalid handle. */
void *DB_RawHandle(DB *db);

/* Fixed signature: 6 parameters matching db.c */
DBResult DB_InsertPart(DB *db, const char *mpn, PartTypes type, double value,
                       const char *package, int64_t *out_id);

double Tolerance_ToPercentage(ToleranceClass tolerance);

/* Ensure the 5th parameter is ToleranceClass, matching the implementation */
DBResult DB_FindClosestPart(DB *db, PartTypes type, double targetValue,
                            const char *package, ToleranceClass tolerance,
                            DBPart *result);

DBResult DB_InsertFabRule(DB *db, const char *fab_name, int layer_count,
                          double min_trace, double min_clearance,
                          double min_drill, double min_annular,
                          int64_t *out_id);
DBResult DB_GetFabRule(DB *db, const char *fab_name, FabRule *out_rule);

DBResult DB_BeginTransaction(DB *db);
DBResult DB_CommitTransaction(DB *db);
DBResult DB_RollbackTransaction(DB *db);

#ifdef __cplusplus
}
#endif
