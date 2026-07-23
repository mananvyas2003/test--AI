#pragma once
// ============================================================================
//  design_export.h
//  Serializers for the Design IR: JSON (web UI), BOM CSV, and KiCad netlist.
// ============================================================================

#include "design.h"
#include "erc.h"
#include "requirements.h"
#include <string>

namespace pcb
{
    class DesignExport
    {
    public:
        // Full machine-readable payload for the web layer.
        static std::string ToJson(const Design& design,
            const Requirements& req,
            const ErcReport& erc);

        // Bill of materials, grouped by value+package, as CSV.
        static std::string ToBomCsv(const Design& design);

        // KiCad-compatible flat netlist (human & tool readable).
        static std::string ToKicadNetlist(const Design& design);
    };
}
