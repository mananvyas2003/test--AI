#pragma once
// ============================================================================
//  erc.h
//  Lightweight Electrical Rule Check over the Design IR. This is the
//  verification layer that makes generated designs trustworthy.
// ============================================================================

#include "design.h"
#include <string>
#include <vector>

namespace pcb
{
    struct ErcIssue
    {
        std::string severity;   // "error" | "warning" | "info"
        std::string message;
    };

    struct ErcReport
    {
        std::vector<ErcIssue> issues;
        int errors = 0;
        int warnings = 0;
        bool Passed() const { return errors == 0; }
    };

    class Erc
    {
    public:
        static ErcReport Check(const Design& design);
    };
}
