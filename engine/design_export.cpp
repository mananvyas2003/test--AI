// ============================================================================
//  design_export.cpp
// ============================================================================

#include "design_export.h"
#include "json_util.h"

#include <map>
#include <sstream>

namespace pcb
{
    using json::Str;
    using json::Num;

    std::string DesignExport::ToJson(const Design& design,
        const Requirements& req,
        const ErcReport& erc)
    {
        std::ostringstream o;
        o << "{\n";
        o << "  \"ok\": true,\n";
        o << "  \"title\": " << Str(design.title) << ",\n";
        o << "  \"prompt\": " << Str(design.prompt) << ",\n";
        o << "  \"summary\": " << Str(design.summary) << ",\n";

        // Requirements interpretation
        o << "  \"requirements\": {\n";
        o << "    \"board_type\": " << Str(req.board_type) << ",\n";
        o << "    \"mcu\": " << Str(req.mcu) << ",\n";
        o << "    \"vin\": " << Num(req.vin) << ",\n";
        o << "    \"vout\": " << Num(req.vout) << ",\n";
        o << "    \"explain\": " << Str(RequirementsEngine::Explain(req)) << "\n";
        o << "  },\n";

        // Fab profile
        o << "  \"fab\": {\n";
        o << "    \"name\": " << Str(design.fab.name) << ",\n";
        o << "    \"layers\": " << design.fab.layer_count << ",\n";
        o << "    \"min_trace_mm\": " << Num(design.fab.min_trace_width_mm) << ",\n";
        o << "    \"min_clearance_mm\": " << Num(design.fab.min_clearance_mm) << ",\n";
        o << "    \"min_drill_mm\": " << Num(design.fab.min_drill_mm) << "\n";
        o << "  },\n";

        // Components
        o << "  \"components\": [\n";
        for (size_t i = 0; i < design.components.size(); ++i)
        {
            const auto& c = design.components[i];
            o << "    {\n";
            o << "      \"ref\": " << Str(c.ref) << ",\n";
            o << "      \"type\": " << Str(c.type) << ",\n";
            o << "      \"value\": " << Str(c.value) << ",\n";
            o << "      \"mpn\": " << Str(c.mpn) << ",\n";
            o << "      \"package\": " << Str(c.package) << ",\n";
            o << "      \"footprint\": " << Str(c.footprint) << ",\n";
            o << "      \"symbol\": " << Str(c.symbol) << ",\n";
            o << "      \"x\": " << Num(c.x) << ",\n";
            o << "      \"y\": " << Num(c.y) << ",\n";
            o << "      \"pins\": [";
            for (size_t p = 0; p < c.pins.size(); ++p)
            {
                const auto& pin = c.pins[p];
                o << "{\"number\":" << Str(pin.number)
                    << ",\"name\":" << Str(pin.name)
                    << ",\"net\":" << Str(pin.net) << "}";
                if (p + 1 < c.pins.size()) o << ",";
            }
            o << "]\n";
            o << "    }" << (i + 1 < design.components.size() ? "," : "") << "\n";
        }
        o << "  ],\n";

        // Nets
        o << "  \"nets\": [\n";
        for (size_t i = 0; i < design.nets.size(); ++i)
        {
            const auto& n = design.nets[i];
            o << "    {\n";
            o << "      \"name\": " << Str(n.name) << ",\n";
            o << "      \"is_power\": " << (n.is_power ? "true" : "false") << ",\n";
            o << "      \"endpoints\": [";
            for (size_t e = 0; e < n.endpoints.size(); ++e)
            {
                o << "{\"ref\":" << Str(n.endpoints[e].ref)
                    << ",\"pin\":" << Str(n.endpoints[e].pin) << "}";
                if (e + 1 < n.endpoints.size()) o << ",";
            }
            o << "]\n";
            o << "    }" << (i + 1 < design.nets.size() ? "," : "") << "\n";
        }
        o << "  ],\n";

        // Notes
        o << "  \"notes\": [";
        for (size_t i = 0; i < design.notes.size(); ++i)
        {
            o << Str(design.notes[i]);
            if (i + 1 < design.notes.size()) o << ",";
        }
        o << "],\n";

        // ERC
        o << "  \"erc\": {\n";
        o << "    \"passed\": " << (erc.Passed() ? "true" : "false") << ",\n";
        o << "    \"errors\": " << erc.errors << ",\n";
        o << "    \"warnings\": " << erc.warnings << ",\n";
        o << "    \"issues\": [";
        for (size_t i = 0; i < erc.issues.size(); ++i)
        {
            o << "{\"severity\":" << Str(erc.issues[i].severity)
                << ",\"message\":" << Str(erc.issues[i].message) << "}";
            if (i + 1 < erc.issues.size()) o << ",";
        }
        o << "]\n";
        o << "  }\n";
        o << "}\n";
        return o.str();
    }

    std::string DesignExport::ToBomCsv(const Design& design)
    {
        // Group by (value|package|mpn).
        struct Row { std::string value, package, mpn, footprint; std::vector<std::string> refs; };
        std::map<std::string, Row> groups;
        for (const auto& c : design.components)
        {
            std::string key = c.value + "|" + c.package + "|" + c.mpn;
            auto& row = groups[key];
            row.value = c.value;
            row.package = c.package;
            row.mpn = c.mpn;
            row.footprint = c.footprint;
            row.refs.push_back(c.ref);
        }

        std::ostringstream o;
        o << "Item,Qty,References,Value,Package,MPN,Footprint\n";
        int item = 1;
        for (auto& kv : groups)
        {
            auto& row = kv.second;
            std::ostringstream refs;
            for (size_t i = 0; i < row.refs.size(); ++i)
            {
                refs << row.refs[i];
                if (i + 1 < row.refs.size()) refs << " ";
            }
            o << item++ << "," << row.refs.size() << ",\"" << refs.str() << "\",\""
                << row.value << "\",\"" << row.package << "\",\""
                << row.mpn << "\",\"" << row.footprint << "\"\n";
        }
        return o.str();
    }

    std::string DesignExport::ToKicadNetlist(const Design& design)
    {
        std::ostringstream o;
        o << "(export (version \"E\")\n";
        o << "  (design (source \"pcbforge\") (tool \"PCBForge Generator\"))\n";
        o << "  (components\n";
        for (const auto& c : design.components)
        {
            o << "    (comp (ref \"" << c.ref << "\")\n";
            o << "      (value \"" << c.value << "\")\n";
            o << "      (footprint \"" << c.footprint << "\")\n";
            if (!c.mpn.empty())
                o << "      (fields (field (name \"MPN\") \"" << c.mpn << "\")))\n";
            else
                o << "      )\n";
        }
        o << "  )\n";
        o << "  (nets\n";
        int code = 1;
        for (const auto& net : design.nets)
        {
            o << "    (net (code \"" << code++ << "\") (name \"" << net.name << "\")\n";
            for (const auto& ep : net.endpoints)
                o << "      (node (ref \"" << ep.ref << "\") (pin \"" << ep.pin << "\"))\n";
            o << "    )\n";
        }
        o << "  )\n";
        o << ")\n";
        return o.str();
    }
}
