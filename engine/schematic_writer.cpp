// ============================================================================
//  schematic_writer.cpp
// ============================================================================

#include "schematic_writer.h"

#include <cmath>
#include <sstream>
#include <iomanip>
#include <vector>

namespace pcb
{
    namespace
    {
        std::string F(double v)
        {
            std::ostringstream ss;
            ss << std::fixed << std::setprecision(4) << v;
            std::string s = ss.str();
            // Trim trailing zeros / dot for compact, stable output.
            size_t dot = s.find('.');
            if (dot != std::string::npos)
            {
                size_t last = s.find_last_not_of('0');
                if (last == dot) last--;
                s.erase(last + 1);
            }
            return s;
        }

        std::string Uuid(int n)
        {
            std::ostringstream ss;
            ss << "00000000-0000-0000-0000-" << std::setw(12) << std::setfill('0') << n;
            return ss.str();
        }

        struct PinGeom
        {
            std::string number;
            std::string name;
            std::string net;
            double ox, oy;       // offset from component origin (== connection point)
            double ax, ay;       // label/stub anchor offset from origin
            double angle;
        };

        // Compute pin geometry for a component based on its pin count.
        std::vector<PinGeom> LayoutPins(const DesignComponent& c)
        {
            std::vector<PinGeom> g;
            const size_t n = c.pins.size();

            if (n <= 2)
            {
                // Vertical 2-pin part: pin1 top, pin2 bottom.
                const double body = 3.81;
                const double stub = 2.54;
                for (size_t i = 0; i < n; ++i)
                {
                    PinGeom p;
                    p.number = c.pins[i].number;
                    p.name = c.pins[i].name;
                    p.net = c.pins[i].net;
                    if (i == 0) { p.oy = body;  p.ay = body + stub;  p.angle = 90; }
                    else { p.oy = -body; p.ay = -body - stub; p.angle = 270; }
                    p.ox = 0; p.ax = 0;
                    g.push_back(p);
                }
            }
            else
            {
                const double half_w = 5.08;
                const double stub = 2.54;
                const double pitch = 2.54;
                const size_t left = (n + 1) / 2;
                const size_t right = n - left;

                auto column = [&](size_t start, size_t count, double xside, double xanchor, double angle)
                {
                    for (size_t k = 0; k < count; ++k)
                    {
                        size_t i = start + k;
                        PinGeom p;
                        p.number = c.pins[i].number;
                        p.name = c.pins[i].name;
                        p.net = c.pins[i].net;
                        double y = (static_cast<double>(count - 1) / 2.0 - static_cast<double>(k)) * pitch;
                        p.ox = xside; p.oy = y;
                        p.ax = xanchor; p.ay = y;
                        p.angle = angle;
                        g.push_back(p);
                    }
                };
                column(0, left, -half_w, -half_w - stub, 180);
                column(left, right, half_w, half_w + stub, 0);
            }
            return g;
        }

        std::string RefPrefixSymbol(const DesignComponent& c)
        {
            if (c.type == "resistor") return "R";
            if (c.type == "capacitor") return "C";
            if (c.type == "led" || c.type == "diode") return "D";
            return "U";
        }
    }

    std::string SchematicWriter::Write(Design& design)
    {
        // ---- Grid placement ------------------------------------------------
        size_t max_side = 1;
        for (const auto& c : design.components)
            max_side = std::max(max_side, (c.pins.size() + 1) / 2);

        const double col_step = 38.1;
        const double row_step = std::max(38.1, static_cast<double>(max_side) * 2.54 + 20.0);
        const int cols = std::max(1, static_cast<int>(std::ceil(std::sqrt((double)design.components.size()))));

        for (size_t i = 0; i < design.components.size(); ++i)
        {
            int r = static_cast<int>(i) / cols;
            int cix = static_cast<int>(i) % cols;
            design.components[i].x = 50.0 + cix * col_step;
            design.components[i].y = 50.0 + r * row_step;
            design.components[i].rotation = 0.0;
        }

        int uuid = 1;
        std::ostringstream o;
        std::ostringstream body;   // symbol instances + wires + labels

        // ---- lib_symbols ---------------------------------------------------
        std::ostringstream libs;
        for (const auto& c : design.components)
        {
            const std::string lib_id = "pcbforge:" + c.ref;
            const std::string prefix = RefPrefixSymbol(c);
            auto pins = LayoutPins(c);

            libs << "    (symbol \"" << lib_id << "\" (in_bom yes) (on_board yes)\n";
            libs << "      (property \"Reference\" \"" << prefix << "\" (at 0 " << F(row_step * 0 + 6.35) << " 0)\n";
            libs << "        (effects (font (size 1.27 1.27))))\n";
            libs << "      (property \"Value\" \"" << c.value << "\" (at 0 -6.35 0)\n";
            libs << "        (effects (font (size 1.27 1.27))))\n";
            libs << "      (symbol \"" << c.ref << "_0_1\"\n";
            // simple body rectangle
            if (c.pins.size() <= 2)
                libs << "        (rectangle (start -1.016 2.54) (end 1.016 -2.54) (stroke (width 0.254) (type default)) (fill (type none)))\n";
            else
            {
                double h = ((double)((c.pins.size() + 1) / 2)) * 2.54 / 2.0 + 1.27;
                libs << "        (rectangle (start -5.08 " << F(h) << ") (end 5.08 " << F(-h) << ") (stroke (width 0.254) (type default)) (fill (type background)))\n";
            }
            libs << "      )\n";
            libs << "      (symbol \"" << c.ref << "_1_1\"\n";
            for (const auto& p : pins)
            {
                libs << "        (pin passive line (at " << F(p.ox) << " " << F(p.oy) << " " << F(p.angle)
                    << ") (length 2.54)\n";
                libs << "          (name \"" << p.name << "\" (effects (font (size 1.016 1.016))))\n";
                libs << "          (number \"" << p.number << "\" (effects (font (size 1.016 1.016)))))\n";
            }
            libs << "      )\n";
            libs << "    )\n";
        }

        // ---- symbol instances + connectivity -------------------------------
        for (const auto& c : design.components)
        {
            const std::string lib_id = "pcbforge:" + c.ref;
            auto pins = LayoutPins(c);
            std::string comp_uuid = Uuid(uuid++);

            body << "  (symbol (lib_id \"" << lib_id << "\") (at " << F(c.x) << " " << F(c.y) << " 0) (unit 1)\n";
            body << "    (in_bom yes) (on_board yes) (uuid " << comp_uuid << ")\n";
            body << "    (property \"Reference\" \"" << c.ref << "\" (at " << F(c.x + 3.81) << " " << F(c.y - 1.27) << " 0)\n";
            body << "      (effects (font (size 1.27 1.27)) (justify left)))\n";
            body << "    (property \"Value\" \"" << c.value << "\" (at " << F(c.x + 3.81) << " " << F(c.y + 1.27) << " 0)\n";
            body << "      (effects (font (size 1.27 1.27)) (justify left)))\n";
            body << "    (property \"Footprint\" \"" << c.footprint << "\" (at " << F(c.x) << " " << F(c.y) << " 0)\n";
            body << "      (effects (font (size 1.27 1.27)) hide))\n";
            if (!c.mpn.empty())
            {
                body << "    (property \"MPN\" \"" << c.mpn << "\" (at " << F(c.x) << " " << F(c.y) << " 0)\n";
                body << "      (effects (font (size 1.27 1.27)) hide))\n";
            }
            for (const auto& p : pins)
                body << "    (pin \"" << p.number << "\" (uuid " << Uuid(uuid++) << "))\n";
            body << "    (instances (project \"pcbforge\"\n";
            body << "      (path \"/" << Uuid(0) << "\" (reference \"" << c.ref << "\") (unit 1))))\n";
            body << "  )\n";

            // Wire stub + net label per pin.
            for (const auto& p : pins)
            {
                if (p.net.empty()) continue;
                double px = c.x + p.ox, py = c.y + p.oy;
                double ax = c.x + p.ax, ay = c.y + p.ay;
                body << "  (wire (pts (xy " << F(px) << " " << F(py) << ") (xy " << F(ax) << " " << F(ay) << "))\n";
                body << "    (stroke (width 0) (type default)) (uuid " << Uuid(uuid++) << "))\n";
                body << "  (label \"" << p.net << "\" (at " << F(ax) << " " << F(ay) << " 0)\n";
                body << "    (effects (font (size 1.27 1.27)) (justify left bottom)) (uuid " << Uuid(uuid++) << "))\n";
            }
        }

        // ---- assemble ------------------------------------------------------
        o << "(kicad_sch (version 20230121) (generator pcbforge)\n";
        o << "  (uuid " << Uuid(999999) << ")\n";
        o << "  (paper \"A4\")\n";
        o << "  (title_block (title \"" << design.title << "\") (comment 1 \"Generated by PCBForge\"))\n";
        o << "  (lib_symbols\n" << libs.str() << "  )\n";
        o << body.str();
        o << ")\n";
        return o.str();
    }
}
