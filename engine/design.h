#pragma once
// ============================================================================
//  design.h
//  The canonical, WRITABLE design intermediate representation (IR).
//  Everything downstream (schematic writer, BOM, netlist, ERC, verifier)
//  consumes this structure. The generator produces it from a prompt.
// ============================================================================

#include <string>
#include <vector>

namespace pcb
{
    // A single physical pin on an instantiated component.
    struct DesignPin
    {
        std::string number;   // "1", "2", "3" ...
        std::string name;     // "GND", "VCC", "A", "K", "~"
        std::string net;      // net name this pin is tied to (filled by generator)
    };

    // A concrete part placed on the board.
    struct DesignComponent
    {
        std::string ref;          // "R1", "U1", "C3", "D2", "J1"
        std::string type;         // "resistor" | "capacitor" | "led" | "ic" | "module" | "connector" | "diode"
        std::string value;        // "4.7k", "100nF", "ESP32-WROOM-32"
        std::string mpn;          // manufacturer part number (resolved from the component DB)
        std::string package;      // "0402" | "0603" | "0805" | "SOT-23" | "Module"
        std::string footprint;    // KiCad footprint id
        std::string symbol;       // KiCad symbol lib id, e.g. "Device:R"
        std::string description;  // human readable

        double x = 0.0;           // schematic placement (mm)
        double y = 0.0;
        double rotation = 0.0;

        std::vector<DesignPin> pins;
    };

    // An electrical net (a named connection between one or more pins).
    struct DesignNet
    {
        struct Endpoint
        {
            std::string ref;   // component reference
            std::string pin;   // pin number
        };

        std::string name;                 // "GND", "+3V3", "NET_1"
        std::vector<Endpoint> endpoints;
        bool is_power = false;            // power / ground rail
    };

    // Fabrication constraints pulled from the DB FabRules table.
    struct FabProfile
    {
        std::string name = "JLCPCB-2Layer";
        int layer_count = 2;
        double min_trace_width_mm = 0.127;
        double min_clearance_mm = 0.127;
        double min_drill_mm = 0.3;
        double min_annular_ring_mm = 0.15;
    };

    // The complete generated design.
    struct Design
    {
        std::string title = "Generated Board";
        std::string prompt;
        std::string summary;

        std::vector<DesignComponent> components;
        std::vector<DesignNet> nets;
        std::vector<std::string> notes;   // design decisions and warnings

        FabProfile fab;

        // Convenience: find a component by reference (returns nullptr if absent).
        DesignComponent* Find(const std::string& ref)
        {
            for (auto& c : components)
                if (c.ref == ref) return &c;
            return nullptr;
        }
    };
}
