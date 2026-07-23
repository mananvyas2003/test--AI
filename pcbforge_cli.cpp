// ============================================================================
//  pcbforge_cli.cpp
//  Unified command-line entry point for the PCBForge platform.
//
//    pcbforge generate --prompt "..." [--out board] [--db parts.db]
//    pcbforge parse <file.kicad_sch> [--db parts.db]
//    pcbforge db seed|topologies [--db parts.db]
//
//  All commands emit a single clean JSON document to stdout so the web layer
//  can consume them directly. Diagnostic chatter from the legacy analysis
//  pipeline is captured and suppressed while JSON is being produced.
// ============================================================================

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// Generation engine
#include "engine/requirements.h"
#include "engine/component_db.h"
#include "engine/generator.h"
#include "engine/schematic_writer.h"
#include "engine/erc.h"
#include "engine/design_export.h"
#include "engine/json_util.h"

// Legacy analysis pipeline (schematic -> netlist), reused for verification.
#include "lexer.h"
#include "parser.h"
#include "interpreter.h"
#include "net_resolver.h"

using namespace pcb;

namespace
{
    // Redirects std::cout to an internal sink for its lifetime.
    struct CoutSilencer
    {
        std::streambuf* old;
        std::ostringstream sink;
        CoutSilencer() { old = std::cout.rdbuf(sink.rdbuf()); }
        ~CoutSilencer() { std::cout.rdbuf(old); }
    };

    std::string ArgValue(int argc, char** argv, const std::string& flag, const std::string& def = "")
    {
        for (int i = 1; i < argc - 1; ++i)
            if (flag == argv[i]) return argv[i + 1];
        return def;
    }

    bool HasFlag(int argc, char** argv, const std::string& flag)
    {
        for (int i = 1; i < argc; ++i)
            if (flag == argv[i]) return true;
        return false;
    }

    std::string ReadStdin()
    {
        std::ostringstream ss;
        ss << std::cin.rdbuf();
        return ss.str();
    }

    void WriteFile(const std::string& path, const std::string& content)
    {
        std::ofstream f(path, std::ios::binary);
        f << content;
    }

    // Runs the legacy parser over generated schematic text and returns a small
    // verification summary comparing reconstructed nets to the design.
    struct Verification
    {
        size_t parsed_components = 0;
        size_t reconstructed_nets = 0;
        bool ok = false;
    };

    Verification VerifySchematic(const std::string& sch_text, const Design& design)
    {
        Verification v;
        CoutSilencer silence;   // suppress the noisy legacy pipeline

        std::vector<char> buffer(sch_text.begin(), sch_text.end());
        buffer.push_back('\0');

        Lexer lexer(buffer.data());
        Parser parser(lexer);
        uint32_t root = parser.Parse();
        if (root == 0) return v;

        Interpreter interpreter(parser.GetPool());
        Schematic schematic = interpreter.Execute(root);

        NetResolver resolver(schematic);
        resolver.Resolve();

        v.parsed_components = schematic.components.size();
        size_t named = 0;
        for (const auto& net : resolver.GetNets())
            if (!net.name.empty()) named++;
        v.reconstructed_nets = named;

        // Expect: every generated component parsed back, and at least the power
        // rails + signal nets reconstructed.
        v.ok = (v.parsed_components == design.components.size()) &&
            (v.reconstructed_nets > 0);
        return v;
    }

    int CmdGenerate(int argc, char** argv)
    {
        std::string prompt = ArgValue(argc, argv, "--prompt");
        if (prompt.empty() && HasFlag(argc, argv, "--stdin"))
            prompt = ReadStdin();
        if (prompt.empty())
        {
            std::cout << "{\"ok\":false,\"error\":\"no prompt provided\"}\n";
            return 1;
        }

        const std::string db_path = ArgValue(argc, argv, "--db", "pcbforge.db");
        const std::string out = ArgValue(argc, argv, "--out", "generated_board");

        ComponentDB db;
        if (!db.Open(db_path))
        {
            std::cout << "{\"ok\":false,\"error\":\"failed to open component database\"}\n";
            return 1;
        }
        db.EnsureSeeded();

        Requirements req = RequirementsEngine::Parse(prompt);
        Generator gen(db);
        Design design = gen.Generate(req);

        ErcReport erc = Erc::Check(design);
        std::string sch = SchematicWriter::Write(design);
        std::string bom = DesignExport::ToBomCsv(design);
        std::string net = DesignExport::ToKicadNetlist(design);

        Verification ver = VerifySchematic(sch, design);

        // Persist artifacts.
        WriteFile(out + ".kicad_sch", sch);
        WriteFile(out + ".bom.csv", bom);
        WriteFile(out + ".net", net);

        // Emit the primary JSON payload, with artifacts + verification appended.
        std::string json = DesignExport::ToJson(design, req, erc);
        // Splice extra fields before the final closing brace.
        if (!json.empty() && json.back() == '\n') json.pop_back();
        if (!json.empty() && json.back() == '}') json.pop_back();

        std::ostringstream extra;
        extra << ",\n  \"artifacts\": {\n";
        extra << "    \"kicad_sch\": " << json::Str(sch) << ",\n";
        extra << "    \"bom_csv\": " << json::Str(bom) << ",\n";
        extra << "    \"netlist\": " << json::Str(net) << "\n";
        extra << "  },\n";
        extra << "  \"files\": {\n";
        extra << "    \"kicad_sch\": " << json::Str(out + ".kicad_sch") << ",\n";
        extra << "    \"bom_csv\": " << json::Str(out + ".bom.csv") << ",\n";
        extra << "    \"netlist\": " << json::Str(out + ".net") << "\n";
        extra << "  },\n";
        extra << "  \"verification\": {\n";
        extra << "    \"parsed_components\": " << ver.parsed_components << ",\n";
        extra << "    \"reconstructed_nets\": " << ver.reconstructed_nets << ",\n";
        extra << "    \"roundtrip_ok\": " << (ver.ok ? "true" : "false") << "\n";
        extra << "  }\n}\n";

        std::cout << json << extra.str();
        return 0;
    }

    int CmdParse(int argc, char** argv)
    {
        std::string content;
        std::string path;
        if (HasFlag(argc, argv, "--stdin"))
            content = ReadStdin();
        else
        {
            for (int i = 2; i < argc; ++i)
            {
                if (argv[i][0] != '-') { path = argv[i]; break; }
            }
            if (path.empty())
            {
                std::cout << "{\"ok\":false,\"error\":\"no input file\"}\n";
                return 1;
            }
            std::ifstream f(path, std::ios::binary);
            if (!f) { std::cout << "{\"ok\":false,\"error\":\"cannot open file\"}\n"; return 1; }
            std::ostringstream ss; ss << f.rdbuf(); content = ss.str();
        }

        size_t comps = 0, wires = 0, nodes = 0, nets = 0, named = 0;
        {
            CoutSilencer silence;
            std::vector<char> buffer(content.begin(), content.end());
            buffer.push_back('\0');
            Lexer lexer(buffer.data());
            Parser parser(lexer);
            uint32_t root = parser.Parse();
            if (root != 0)
            {
                Interpreter interp(parser.GetPool());
                Schematic sch = interp.Execute(root);
                NetResolver res(sch);
                res.Resolve();
                comps = sch.components.size();
                wires = sch.wires.size();
                nodes = res.GetNodes().size();
                nets = res.GetNets().size();
                for (const auto& n : res.GetNets()) if (!n.name.empty()) named++;
                res.ExportDashboardData("dashboard_data.json");
            }
        }

        std::ostringstream o;
        o << "{\n  \"ok\": true,\n";
        o << "  \"source\": " << json::Str(path) << ",\n";
        o << "  \"components\": " << comps << ",\n";
        o << "  \"wires\": " << wires << ",\n";
        o << "  \"nodes\": " << nodes << ",\n";
        o << "  \"nets\": " << nets << ",\n";
        o << "  \"named_nets\": " << named << ",\n";
        o << "  \"dashboard\": \"dashboard_data.json\"\n}\n";
        std::cout << o.str();
        return 0;
    }

    int CmdDb(int argc, char** argv)
    {
        const std::string db_path = ArgValue(argc, argv, "--db", "pcbforge.db");
        const std::string sub = (argc > 2) ? argv[2] : "seed";

        ComponentDB db;
        if (!db.Open(db_path))
        {
            std::cout << "{\"ok\":false,\"error\":\"failed to open db\"}\n";
            return 1;
        }
        db.EnsureSeeded();

        if (sub == "topologies")
        {
            auto tops = db.ListTopologies();
            std::ostringstream o;
            o << "{\n  \"ok\": true,\n  \"topologies\": [\n";
            for (size_t i = 0; i < tops.size(); ++i)
            {
                o << "    {\"name\":" << json::Str(tops[i].name)
                    << ",\"description\":" << json::Str(tops[i].description)
                    << ",\"category\":" << json::Str(tops[i].category) << "}"
                    << (i + 1 < tops.size() ? "," : "") << "\n";
            }
            o << "  ]\n}\n";
            std::cout << o.str();
        }
        else
        {
            std::cout << "{\n  \"ok\": true,\n  \"db\": " << json::Str(db_path)
                << ",\n  \"parts\": " << db.PartCount() << "\n}\n";
        }
        return 0;
    }

    void Usage()
    {
        std::cout <<
            "PCBForge - prompt to PCB platform\n"
            "Usage:\n"
            "  pcbforge generate --prompt \"...\" [--out board] [--db parts.db]\n"
            "  pcbforge generate --stdin [--out board]\n"
            "  pcbforge parse <file.kicad_sch>\n"
            "  pcbforge parse --stdin\n"
            "  pcbforge db [seed|topologies] [--db parts.db]\n";
    }
}

int main(int argc, char** argv)
{
    if (argc < 2) { Usage(); return 1; }
    std::string cmd = argv[1];

    if (cmd == "generate") return CmdGenerate(argc, argv);
    if (cmd == "parse")    return CmdParse(argc, argv);
    if (cmd == "db")       return CmdDb(argc, argv);

    Usage();
    return 1;
}
