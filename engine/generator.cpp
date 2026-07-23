// ============================================================================
//  generator.cpp
// ============================================================================

#include "generator.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>

namespace pcb
{
    std::string Generator::NextRef(const std::string& prefix, int& counter)
    {
        return prefix + std::to_string(++counter);
    }

    std::string Generator::RailName(double volts)
    {
        if (std::abs(volts - 3.3) < 0.05) return "+3V3";
        if (std::abs(volts - 1.8) < 0.05) return "+1V8";
        std::ostringstream ss;
        if (std::abs(volts - std::round(volts)) < 0.01)
            ss << "+" << static_cast<int>(std::round(volts)) << "V";
        else
            ss << "+" << volts << "V";
        return ss.str();
    }

    // ---- Primitive builders -------------------------------------------------

    std::string Generator::AddResistor(double ohms, const std::string& a, const std::string& b)
    {
        DesignComponent c;
        c.ref = NextRef("R", counter_R);
        c.type = "resistor";
        c.symbol = "Device:R";
        c.package = "0603";
        c.footprint = "Resistor_SMD:R_0603_1608Metric";

        PartMatch m = db_.FindResistor(ohms, c.package);
        if (m.found) { c.mpn = m.mpn; ohms = m.value; }
        std::ostringstream v;
        if (ohms >= 1e6) v << (ohms / 1e6) << "M";
        else if (ohms >= 1e3) v << (ohms / 1e3) << "k";
        else v << ohms << "R";
        c.value = v.str();
        c.description = "Resistor " + c.value;

        c.pins.push_back({ "1", "~", a });
        c.pins.push_back({ "2", "~", b });
        design_.components.push_back(c);
        return c.ref;
    }

    std::string Generator::AddCapacitor(double farads, const std::string& a, const std::string& b)
    {
        DesignComponent c;
        c.ref = NextRef("C", counter_C);
        c.type = "capacitor";
        c.symbol = "Device:C";
        c.package = "0603";
        c.footprint = "Capacitor_SMD:C_0603_1608Metric";

        PartMatch m = db_.FindCapacitor(farads, c.package);
        if (m.found) { c.mpn = m.mpn; farads = m.value; }
        std::ostringstream v;
        if (farads >= 1e-6) v << (farads * 1e6) << "uF";
        else if (farads >= 1e-9) v << (farads * 1e9) << "nF";
        else v << (farads * 1e12) << "pF";
        c.value = v.str();
        c.description = "Capacitor " + c.value;

        c.pins.push_back({ "1", "~", a });
        c.pins.push_back({ "2", "~", b });
        design_.components.push_back(c);
        return c.ref;
    }

    std::string Generator::AddLED(const std::string& anode_net, const std::string& gnd, double series_ohms)
    {
        // series resistor from anode_net to an internal node, LED to GND.
        std::string mid = "N_" + anode_net + "_LED" + std::to_string(counter_D + 1);
        AddResistor(series_ohms, anode_net, mid);

        DesignComponent d;
        d.ref = NextRef("D", counter_D);
        d.type = "led";
        d.symbol = "Device:LED";
        d.value = "LED";
        d.package = "0603";
        d.footprint = "LED_SMD:LED_0603_1608Metric";
        d.description = "Indicator LED";
        d.pins.push_back({ "1", "K", gnd });   // cathode
        d.pins.push_back({ "2", "A", mid });    // anode
        design_.components.push_back(d);
        return d.ref;
    }

    std::string Generator::AddLDO(const std::string& vin_net, const std::string& vout_net, const std::string& gnd)
    {
        DesignComponent u;
        u.ref = NextRef("U", counter_U);
        u.type = "ic";
        u.symbol = "Regulator_Linear:AMS1117-3.3";
        u.value = "AMS1117-3.3";
        u.package = "SOT-223";
        u.footprint = "Package_TO_SOT_SMD:SOT-223-3_TabPin2";
        u.description = "3.3V LDO regulator";
        // AMS1117 pinout: 1=GND, 2=VOUT, 3=VIN
        u.pins.push_back({ "1", "GND", gnd });
        u.pins.push_back({ "2", "VO", vout_net });
        u.pins.push_back({ "3", "VI", vin_net });
        design_.components.push_back(u);

        // Input + output capacitors.
        AddCapacitor(10e-6, vin_net, gnd);
        AddCapacitor(22e-6, vout_net, gnd);
        design_.notes.push_back("LDO " + u.ref + " (AMS1117-3.3) regulates " + vin_net + " to " + vout_net);
        return u.ref;
    }

    std::string Generator::AddButton(const std::string& sig_net, const std::string& gnd)
    {
        DesignComponent sw;
        sw.ref = NextRef("SW", counter_SW);
        sw.type = "connector"; // tactile switch treated as a 2-pin part
        sw.symbol = "Switch:SW_Push";
        sw.value = "SW_Push";
        sw.package = "SMD";
        sw.footprint = "Button_Switch_SMD:SW_SPST_CK_RS282G05A3";
        sw.description = "Momentary push button";
        sw.pins.push_back({ "1", "1", sig_net });
        sw.pins.push_back({ "2", "2", gnd });
        design_.components.push_back(sw);
        return sw.ref;
    }

    std::string Generator::AddPowerHeader(const std::string& vplus, const std::string& gnd)
    {
        DesignComponent j;
        j.ref = NextRef("J", counter_J);
        j.type = "connector";
        j.symbol = "Connector:Conn_01x02_Pin";
        j.value = "PWR_IN";
        j.package = "Header_2.54mm";
        j.footprint = "Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical";
        j.description = "Power input header";
        j.pins.push_back({ "1", "V+", vplus });
        j.pins.push_back({ "2", "GND", gnd });
        design_.components.push_back(j);
        return j.ref;
    }

    std::string Generator::AddUsbC(const std::string& vbus, const std::string& gnd,
        const std::string& dp, const std::string& dm)
    {
        DesignComponent j;
        j.ref = NextRef("J", counter_J);
        j.type = "connector";
        j.symbol = "Connector:USB_C_Receptacle_USB2.0";
        j.value = "USB-C";
        j.package = "USB-C";
        j.footprint = "Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12";
        j.description = "USB-C receptacle (power + data)";
        j.pins.push_back({ "1", "VBUS", vbus });
        j.pins.push_back({ "2", "GND", gnd });
        j.pins.push_back({ "3", "CC1", "CC1" });
        j.pins.push_back({ "4", "CC2", "CC2" });
        j.pins.push_back({ "5", "DP", dp });
        j.pins.push_back({ "6", "DM", dm });
        design_.components.push_back(j);

        // CC pull-down resistors (5.1k) mark a UFP sink -> receives 5V.
        AddResistor(5100, "CC1", gnd);
        AddResistor(5100, "CC2", gnd);
        design_.notes.push_back("USB-C sink configured with 5.1k CC resistors for 5V VBUS");
        return j.ref;
    }

    std::string Generator::AddGenericIc(const std::string& value, const std::string& footprint,
        const std::vector<std::pair<std::string, std::string>>& pin_nets)
    {
        DesignComponent u;
        u.ref = NextRef("U", counter_U);
        u.type = "ic";
        u.symbol = "generic:IC";
        u.value = value;
        u.footprint = footprint;
        u.description = value;
        int n = 1;
        for (const auto& pn : pin_nets)
            u.pins.push_back({ std::to_string(n++), pn.first, pn.second });
        design_.components.push_back(u);
        return u.ref;
    }

    std::string Generator::AddEsp32(const Requirements& req,
        const std::string& v3v3, const std::string& gnd)
    {
        std::vector<std::pair<std::string, std::string>> pins = {
            {"GND",  gnd},
            {"3V3",  v3v3},
            {"EN",   "EN"},
            {"IO0",  "IO0"},
            {"TXD0", "TXD0"},
            {"RXD0", "RXD0"},
            {"IO2",  "IO2"},
        };
        if (req.i2c)
        {
            pins.push_back({ "IO21_SDA", "SDA" });
            pins.push_back({ "IO22_SCL", "SCL" });
        }
        DesignComponent u;
        u.ref = NextRef("U", counter_U);
        u.type = "module";
        u.symbol = "RF_Module:ESP32-WROOM-32";
        u.value = "ESP32-WROOM-32";
        u.package = "Module";
        u.footprint = "RF_Module:ESP32-WROOM-32";
        u.description = "ESP32-WROOM-32 WiFi/BLE module";
        int n = 1;
        for (auto& pn : pins)
            u.pins.push_back({ std::to_string(n++), pn.first, pn.second });
        design_.components.push_back(u);

        // EN strapping: pull-up + RC delay, plus reset button.
        AddResistor(10000, v3v3, "EN");
        AddCapacitor(100e-9, "EN", gnd);
        AddButton("EN", gnd);
        // IO0 boot strap: pull-up + boot button.
        AddResistor(10000, v3v3, "IO0");
        AddButton("IO0", gnd);
        design_.notes.push_back("ESP32 EN/IO0 strapping and reset/boot buttons added");
        return u.ref;
    }

    void Generator::AddDecoupling(int count, const std::string& vcc, const std::string& gnd)
    {
        for (int i = 0; i < count; ++i)
            AddCapacitor(100e-9, vcc, gnd);
    }

    // ---- Net construction ---------------------------------------------------

    void Generator::BuildNets()
    {
        std::map<std::string, DesignNet> by_name;
        for (const auto& comp : design_.components)
        {
            for (const auto& pin : comp.pins)
            {
                if (pin.net.empty()) continue;
                auto& net = by_name[pin.net];
                net.name = pin.net;
                net.endpoints.push_back({ comp.ref, pin.number });
                if (pin.net == "GND" || pin.net[0] == '+')
                    net.is_power = true;
            }
        }
        design_.nets.clear();
        for (auto& kv : by_name)
            design_.nets.push_back(kv.second);
    }

    // ---- Top-level orchestration -------------------------------------------

    Design Generator::Generate(const Requirements& req)
    {
        design_ = Design();
        design_.prompt = req.raw_prompt;
        design_.fab = db_.GetFab(req.fab);

        const std::string GND = "GND";
        const std::string VIN = RailName(req.vin);
        const std::string V33 = RailName(req.vout);

        std::ostringstream title;

        if (req.board_type == "esp32_node")
        {
            title << "ESP32 IoT Node";
            // Power entry
            if (req.usb_c) AddUsbC(VIN, GND, "USB_DP", "USB_DM");
            else AddPowerHeader(VIN, GND);
            // Regulation 5V -> 3.3V
            AddLDO(VIN, V33, GND);
            // MCU
            AddEsp32(req, V33, GND);
            // Decoupling on the 3.3V rail
            AddDecoupling(2, V33, GND);
            // Status LED on IO2
            AddLED("IO2", GND, 330);
            // I2C pull-ups + optional sensor
            if (req.i2c)
            {
                AddResistor(4700, V33, "SDA");
                AddResistor(4700, V33, "SCL");
            }
            if (!req.sensors.empty())
            {
                AddGenericIc(req.sensors.front(), "Package_LGA:LGA-8_2x2.5mm_P0.65mm",
                    { {"VDD", V33}, {"GND", GND}, {"SDA", "SDA"}, {"SCL", "SCL"} });
                AddCapacitor(100e-9, V33, GND);
            }
        }
        else if (req.board_type == "power_supply")
        {
            title << "Power Supply " << VIN << "->" << V33;
            AddPowerHeader(VIN, GND);
            AddCapacitor(10e-6, VIN, GND);
            AddLDO(VIN, V33, GND);
            AddPowerHeader(V33, GND);   // output header
            AddLED(V33, GND, 1000);      // power-on indicator
        }
        else if (req.board_type == "led_blinker")
        {
            title << (req.led_count > 1 ? std::to_string(req.led_count) + "x " : "") << "LED Board";
            AddPowerHeader(VIN, GND);
            AddCapacitor(100e-9, VIN, GND);
            int leds = std::max(1, req.led_count);
            for (int i = 0; i < leds; ++i)
                AddLED(VIN, GND, 330);
        }
        else if (req.board_type == "arduino_uno_mini" || req.board_type == "rp2040" || req.board_type == "stm32")
        {
            title << req.mcu << " Board";
            if (req.usb_c || req.usb) AddUsbC(RailName(5.0), GND, "USB_DP", "USB_DM");
            else AddPowerHeader(RailName(5.0), GND);
            if (req.needs_regulator) AddLDO(RailName(5.0), V33, GND);
            const std::string VCC = req.needs_regulator ? V33 : RailName(5.0);
            AddGenericIc(req.mcu,
                req.mcu == "RP2040" ? "Package_DFN_QFN:QFN-56-1EP_7x7mm_P0.4mm" :
                (req.mcu == "ATmega328P" ? "Package_QFP:TQFP-32_7x7mm_P0.8mm" :
                    "Package_QFP:LQFP-48_7x7mm_P0.5mm"),
                { {"VCC", VCC}, {"GND", GND}, {"IO1", "IO1"}, {"IO2", "IO2"} });
            AddDecoupling(2, VCC, GND);
            AddLED("IO2", GND, 330);
        }
        else
        {
            title << "Custom Board";
            AddPowerHeader(VIN, GND);
            if (req.needs_regulator) AddLDO(VIN, V33, GND);
            const std::string VCC = req.needs_regulator ? V33 : VIN;
            AddDecoupling(1, VCC, GND);
            AddLED(VCC, GND, 330);
        }

        design_.title = title.str();
        BuildNets();

        // Summary
        std::ostringstream sum;
        sum << design_.components.size() << " components, "
            << design_.nets.size() << " nets. "
            << RequirementsEngine::Explain(req);
        design_.summary = sum.str();

        return design_;
    }
}
