#pragma once
// ============================================================================
//  component_db.h
//  C++ RAII wrapper over the vendored PCB-AI-Database (SQLite) C API.
//
//  - Uses the tested C API (db.c / catalogue.c) for Parts + FabRules + seeding.
//  - Adds Topology management (the schema defined those tables but shipped no
//    CRUD) by operating directly on the exposed sqlite3 handle.
//
//  This is the concrete integration point between the parts database and the
//  generation engine: every passive on the BOM is resolved to a real MPN here.
// ============================================================================

#include <string>
#include <vector>

#include "design.h"   // pcb::FabProfile

namespace pcb
{
    struct PartMatch
    {
        bool found = false;
        std::string mpn;
        double value = 0.0;
        std::string package;
    };

    struct TopologyInfo
    {
        std::string name;
        std::string description;
        std::string category;
    };

    class ComponentDB
    {
    public:
        ComponentDB() = default;
        ~ComponentDB();

        ComponentDB(const ComponentDB&) = delete;
        ComponentDB& operator=(const ComponentDB&) = delete;

        bool Open(const std::string& path);
        void Close();
        bool IsOpen() const { return handle_ != nullptr; }

        // Idempotent: seeds E24 resistors, E6 capacitors, the default fab rule,
        // and the built-in topology catalogue if the DB is empty.
        void EnsureSeeded();

        // Resolve a target value to the nearest catalogued part (real MPN).
        PartMatch FindResistor(double ohms, const std::string& package = "0603");
        PartMatch FindCapacitor(double farads, const std::string& package = "0603");

        // Fabrication constraints (falls back to sane defaults if absent).
        FabProfile GetFab(const std::string& name = "JLCPCB-2Layer");

        // Topology catalogue (stored in the DB Topologies table).
        bool UpsertTopology(const std::string& name,
            const std::string& description,
            const std::string& category);
        std::vector<TopologyInfo> ListTopologies();

        int PartCount();

    private:
        void SeedTopologies();

        // Opaque C handle (DB*). void* to keep this header free of the C header.
        void* db_ = nullptr;
        // sqlite3* borrowed from db_ for the topology tables.
        void* handle_ = nullptr;
    };
}
