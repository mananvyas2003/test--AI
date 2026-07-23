#pragma once
// ============================================================================
//  generator.h
//  The "design brain": turns structured Requirements into a concrete Design by
//  composing reusable circuit topologies and resolving every passive to a real
//  catalogue part via the ComponentDB.
// ============================================================================

#include "design.h"
#include "requirements.h"
#include "component_db.h"

namespace pcb
{
    class Generator
    {
    public:
        explicit Generator(ComponentDB& db) : db_(db) {}

        Design Generate(const Requirements& req);

    private:
        ComponentDB& db_;
        Design design_;

        int counter_R = 0, counter_C = 0, counter_U = 0,
            counter_D = 0, counter_J = 0, counter_SW = 0, counter_Y = 0;

        std::string NextRef(const std::string& prefix, int& counter);
        static std::string RailName(double volts);

        // Topology builders. Each returns the primary component reference.
        std::string AddResistor(double ohms, const std::string& a, const std::string& b);
        std::string AddCapacitor(double farads, const std::string& a, const std::string& b);
        std::string AddLED(const std::string& anode_net, const std::string& gnd, double series_ohms);
        std::string AddLDO(const std::string& vin_net, const std::string& vout_net, const std::string& gnd);
        std::string AddButton(const std::string& sig_net, const std::string& gnd);
        std::string AddPowerHeader(const std::string& vplus, const std::string& gnd);
        std::string AddUsbC(const std::string& vbus, const std::string& gnd,
            const std::string& dp, const std::string& dm);
        std::string AddEsp32(const Requirements& req,
            const std::string& v3v3, const std::string& gnd);
        std::string AddGenericIc(const std::string& value, const std::string& footprint,
            const std::vector<std::pair<std::string, std::string>>& pin_nets);
        void AddDecoupling(int count, const std::string& vcc, const std::string& gnd);

        // After all parts are placed, derive the net list from pin assignments.
        void BuildNets();
    };
}
