#pragma once
// ============================================================================
//  schematic_writer.h
//  Design IR -> KiCad 7 (.kicad_sch) S-expression.
//
//  Connectivity is expressed with net labels on short wire stubs at every pin.
//  The emitted geometry is intentionally consistent with this project's own
//  interpreter/net-resolver, so a generated schematic can be parsed straight
//  back to verify that the reconstructed nets match the design (a closed loop).
// ============================================================================

#include "design.h"
#include <string>

namespace pcb
{
    class SchematicWriter
    {
    public:
        // Places components on a grid (mutates x/y) and returns the schematic text.
        static std::string Write(Design& design);
    };
}
