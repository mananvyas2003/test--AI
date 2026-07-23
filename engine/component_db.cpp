// ============================================================================
//  component_db.cpp
// ============================================================================

#include "component_db.h"

extern "C" {
#include "db.h"
#include "catalogue.h"
#include "sqlite3.h"
}

#include <iostream>

namespace pcb
{
    ComponentDB::~ComponentDB()
    {
        Close();
    }

    bool ComponentDB::Open(const std::string& path)
    {
        Close();
        DB* db = DB_open(path.c_str());
        if (!db) return false;
        db_ = static_cast<void*>(db);
        handle_ = DB_RawHandle(db);
        return handle_ != nullptr;
    }

    void ComponentDB::Close()
    {
        if (db_)
        {
            DB_close(static_cast<DB*>(db_));
            db_ = nullptr;
            handle_ = nullptr;
        }
    }

    int ComponentDB::PartCount()
    {
        if (!handle_) return 0;
        sqlite3* h = static_cast<sqlite3*>(handle_);
        sqlite3_stmt* stmt = nullptr;
        int count = 0;
        if (sqlite3_prepare_v2(h, "SELECT COUNT(*) FROM Parts;", -1, &stmt, nullptr) == SQLITE_OK)
        {
            if (sqlite3_step(stmt) == SQLITE_ROW)
                count = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
        return count;
    }

    void ComponentDB::EnsureSeeded()
    {
        if (!db_) return;
        DB* db = static_cast<DB*>(db_);

        // Fab rules
        FabRule fr;
        if (DB_GetFabRule(db, "JLCPCB-2Layer", &fr) != DB_OK)
            SeedFabRules(db);

        // Parts
        if (PartCount() == 0)
        {
            int r = GenerateE24Resistors(db);
            int c = GenerateE6Capacitors(db);
            std::cerr << "[db] seeded " << r << " resistors, " << c << " capacitors\n";
        }

        SeedTopologies();
    }

    PartMatch ComponentDB::FindResistor(double ohms, const std::string& package)
    {
        PartMatch out;
        if (!db_) return out;
        DBPart p;
        if (DB_FindClosestPart(static_cast<DB*>(db_), PART_RESISTOR, ohms,
            package.c_str(), TOLERANCE_E24, &p) == DB_OK)
        {
            out.found = true;
            out.mpn = p.mpn;
            out.value = p.value;
            out.package = p.package;
        }
        return out;
    }

    PartMatch ComponentDB::FindCapacitor(double farads, const std::string& package)
    {
        PartMatch out;
        if (!db_) return out;
        DBPart p;
        if (DB_FindClosestPart(static_cast<DB*>(db_), PART_CAPACITOR, farads,
            package.c_str(), TOLERANCE_E12, &p) == DB_OK)
        {
            out.found = true;
            out.mpn = p.mpn;
            out.value = p.value;
            out.package = p.package;
        }
        return out;
    }

    FabProfile ComponentDB::GetFab(const std::string& name)
    {
        FabProfile fp;
        fp.name = name;
        if (!db_) return fp;
        FabRule fr;
        if (DB_GetFabRule(static_cast<DB*>(db_), name.c_str(), &fr) == DB_OK)
        {
            fp.layer_count = fr.layer_count;
            fp.min_trace_width_mm = fr.min_trace_width_mm;
            fp.min_clearance_mm = fr.min_clearance_mm;
            fp.min_drill_mm = fr.min_drill_mm;
            fp.min_annular_ring_mm = fr.min_annular_ring_mm;
        }
        return fp;
    }

    bool ComponentDB::UpsertTopology(const std::string& name,
        const std::string& description,
        const std::string& category)
    {
        if (!handle_) return false;
        sqlite3* h = static_cast<sqlite3*>(handle_);
        const char* sql =
            "INSERT INTO Topologies (name, description, category) VALUES (?,?,?) "
            "ON CONFLICT(name) DO UPDATE SET description=excluded.description, "
            "category=excluded.category;";
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(h, sql, -1, &stmt, nullptr) != SQLITE_OK)
            return false;
        sqlite3_bind_text(stmt, 1, name.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, description.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, category.c_str(), -1, SQLITE_TRANSIENT);
        bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
        sqlite3_finalize(stmt);
        return ok;
    }

    std::vector<TopologyInfo> ComponentDB::ListTopologies()
    {
        std::vector<TopologyInfo> out;
        if (!handle_) return out;
        sqlite3* h = static_cast<sqlite3*>(handle_);
        sqlite3_stmt* stmt = nullptr;
        const char* sql = "SELECT name, description, category FROM Topologies ORDER BY category, name;";
        if (sqlite3_prepare_v2(h, sql, -1, &stmt, nullptr) != SQLITE_OK)
            return out;
        while (sqlite3_step(stmt) == SQLITE_ROW)
        {
            TopologyInfo t;
            const unsigned char* n = sqlite3_column_text(stmt, 0);
            const unsigned char* d = sqlite3_column_text(stmt, 1);
            const unsigned char* c = sqlite3_column_text(stmt, 2);
            t.name = n ? reinterpret_cast<const char*>(n) : "";
            t.description = d ? reinterpret_cast<const char*>(d) : "";
            t.category = c ? reinterpret_cast<const char*>(c) : "";
            out.push_back(t);
        }
        sqlite3_finalize(stmt);
        return out;
    }

    void ComponentDB::SeedTopologies()
    {
        // The generator's building blocks, recorded in the DB so the catalogue
        // is queryable and the platform can present available circuit templates.
        UpsertTopology("Decoupling_100nF", "0.1uF bypass cap per IC power pin", "power");
        UpsertTopology("Bulk_10uF", "Bulk reservoir capacitor on a power rail", "power");
        UpsertTopology("LDO_3V3", "Linear regulator 5V->3.3V with in/out caps", "power");
        UpsertTopology("LED_Indicator", "LED with series current-limiting resistor", "indicator");
        UpsertTopology("PullUp_I2C", "4.7k pull-ups on SDA/SCL", "interface");
        UpsertTopology("Reset_Button", "Momentary reset with pull-up and debounce cap", "interface");
        UpsertTopology("USB_C_Power", "USB-C receptacle with 5.1k CC resistors", "interface");
        UpsertTopology("ESP32_Core", "ESP32-WROOM module core with EN/BOOT strapping", "mcu");
        UpsertTopology("MCU_Crystal", "Crystal oscillator with load capacitors", "mcu");
    }
}
