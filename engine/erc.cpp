// ============================================================================
//  erc.cpp
// ============================================================================

#include "erc.h"

#include <algorithm>
#include <set>

namespace pcb
{
    namespace
    {
        void Add(ErcReport& r, const std::string& sev, const std::string& msg)
        {
            r.issues.push_back({ sev, msg });
            if (sev == "error") r.errors++;
            else if (sev == "warning") r.warnings++;
        }
    }

    ErcReport Erc::Check(const Design& design)
    {
        ErcReport report;

        // 1. Component sanity.
        std::set<std::string> refs;
        for (const auto& c : design.components)
        {
            if (c.ref.empty())
                Add(report, "error", "Component with empty reference designator");
            else if (!refs.insert(c.ref).second)
                Add(report, "error", "Duplicate reference designator: " + c.ref);

            if (c.pins.empty())
                Add(report, "warning", c.ref + " has no pins defined");

            for (const auto& p : c.pins)
                if (p.net.empty())
                    Add(report, "warning", c.ref + " pin " + p.number + " is unconnected (floating)");
        }

        // 2. Net sanity: single-pin nets are floating.
        bool has_gnd = false;
        bool has_power = false;
        for (const auto& net : design.nets)
        {
            if (net.name == "GND") has_gnd = true;
            if (net.is_power && net.name != "GND") has_power = true;

            if (net.endpoints.size() < 2)
                Add(report, "warning", "Net '" + net.name + "' has only " +
                    std::to_string(net.endpoints.size()) + " connection (floating net)");
        }

        if (!has_gnd)
            Add(report, "error", "No GND net present in the design");
        if (!has_power)
            Add(report, "error", "No power rail present in the design");

        // 3. Power integrity: every power rail should have a source
        //    (a regulator output, or a connector/header supplying it).
        for (const auto& net : design.nets)
        {
            if (!net.is_power || net.name == "GND") continue;
            bool sourced = false;
            for (const auto& ep : net.endpoints)
            {
                for (const auto& c : design.components)
                {
                    if (c.ref != ep.ref) continue;
                    if (c.type == "connector" || c.type == "ic")
                        sourced = true;
                }
            }
            if (!sourced)
                Add(report, "warning", "Power rail '" + net.name +
                    "' has no obvious source (connector or regulator)");
        }

        if (report.errors == 0 && report.warnings == 0)
            Add(report, "info", "All electrical rule checks passed");

        return report;
    }
}
