// ============================================================================
//  requirements.cpp
// ============================================================================

#include "requirements.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace pcb
{
    namespace
    {
        std::string Lower(std::string s)
        {
            std::transform(s.begin(), s.end(), s.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return s;
        }

        bool Has(const std::string& hay, const std::string& needle)
        {
            return hay.find(needle) != std::string::npos;
        }

        // Finds a number that immediately precedes a unit token, e.g. "3.3v",
        // "12 v", "5volt". Returns fallback if none found.
        double FindValueBeforeUnit(const std::string& text,
            const std::vector<std::string>& units,
            double fallback)
        {
            for (const auto& unit : units)
            {
                size_t pos = 0;
                while ((pos = text.find(unit, pos)) != std::string::npos)
                {
                    // Walk backwards over optional space then digits/dot.
                    long i = static_cast<long>(pos) - 1;
                    while (i >= 0 && text[i] == ' ') i--;
                    long end = i;
                    while (i >= 0 && (std::isdigit(static_cast<unsigned char>(text[i])) || text[i] == '.'))
                        i--;
                    long start = i + 1;
                    if (start <= end)
                    {
                        try
                        {
                            return std::stod(text.substr(start, end - start + 1));
                        }
                        catch (...) {}
                    }
                    pos += unit.size();
                }
            }
            return fallback;
        }

        // Finds an integer that appears near a keyword, e.g. "3 leds" or
        // "3 blinking leds". Scans backwards from the keyword across intervening
        // words for the nearest digit run (bounded window to avoid grabbing
        // unrelated numbers like voltages).
        int CountBeforeWord(const std::string& text, const std::string& word, int fallback)
        {
            size_t pos = text.find(word);
            if (pos == std::string::npos) return fallback;

            long window_start = static_cast<long>(pos) - 20;
            if (window_start < 0) window_start = 0;

            // Walk backwards to find the closest digit run before the keyword.
            for (long i = static_cast<long>(pos) - 1; i >= window_start; --i)
            {
                if (std::isdigit(static_cast<unsigned char>(text[i])))
                {
                    long end = i;
                    long start = i;
                    while (start >= 0 && std::isdigit(static_cast<unsigned char>(text[start]))) start--;
                    start++;
                    // Reject if it is actually part of a voltage like "3.3v".
                    if (end + 1 < static_cast<long>(text.size()) &&
                        (text[end + 1] == '.' || text[end + 1] == 'v'))
                        continue;
                    try { return std::stoi(text.substr(start, end - start + 1)); }
                    catch (...) {}
                }
            }
            return fallback;
        }
    }

    Requirements RequirementsEngine::Parse(const std::string& prompt)
    {
        Requirements r;
        r.raw_prompt = prompt;
        const std::string t = Lower(prompt);

        // ---- Controller detection ------------------------------------------
        if (Has(t, "esp32") || Has(t, "esp-32"))
        {
            r.mcu = "ESP32";
            r.board_type = "esp32_node";
            r.wifi = true;
            r.bluetooth = true;
            r.vout = 3.3;
            r.needs_regulator = true;
        }
        else if (Has(t, "rp2040") || Has(t, "pico"))
        {
            r.mcu = "RP2040";
            r.board_type = "rp2040";
            r.vout = 3.3;
            r.needs_regulator = true;
        }
        else if (Has(t, "atmega") || Has(t, "arduino") || Has(t, "328"))
        {
            r.mcu = "ATmega328P";
            r.board_type = "arduino_uno_mini";
            r.vout = 5.0;
        }
        else if (Has(t, "stm32"))
        {
            r.mcu = "STM32";
            r.board_type = "stm32";
            r.vout = 3.3;
            r.needs_regulator = true;
        }

        // ---- Archetypes without an MCU -------------------------------------
        if (r.mcu == "none")
        {
            // Order matters: a "power supply ... with an LED" is a power board,
            // not an LED board, so match supply/regulator intent first.
            if (Has(t, "power supply") || Has(t, "regulator") || Has(t, "supply")
                || Has(t, "buck") || Has(t, "ldo") || Has(t, "voltage regulator"))
                r.board_type = "power_supply";
            else if (Has(t, "sensor"))
                r.board_type = "sensor_node";
            else if (Has(t, "blink") || Has(t, "led"))
                r.board_type = "led_blinker";
        }

        // ---- Voltages ------------------------------------------------------
        double detected_out = FindValueBeforeUnit(t, { "v", "volt", "volts" }, -1.0);
        // Interpret common phrasing: "5v to 3.3v", "input 12v output 5v"
        if (Has(t, "12v") || Has(t, "12 v")) r.vin = 12.0;
        else if (Has(t, "9v") || Has(t, "9 v")) r.vin = 9.0;
        else if (Has(t, "5v") || Has(t, "usb")) r.vin = 5.0;

        if (Has(t, "3.3") || Has(t, "3v3")) r.vout = 3.3;
        else if (Has(t, "1.8")) r.vout = 1.8;
        else if (Has(t, "5v out") || Has(t, "output 5") || (detected_out == 5.0 && r.mcu == "none")) r.vout = 5.0;

        if (r.vin > r.vout + 0.3) r.needs_regulator = true;

        // ---- Peripherals ---------------------------------------------------
        r.usb = Has(t, "usb");
        r.usb_c = Has(t, "usb-c") || Has(t, "usb c") || Has(t, "type-c") || Has(t, "typec");
        r.wifi = r.wifi || Has(t, "wifi") || Has(t, "wi-fi");
        r.bluetooth = r.bluetooth || Has(t, "bluetooth") || Has(t, "ble");
        r.i2c = Has(t, "i2c") || Has(t, "iic");
        r.spi = Has(t, "spi");
        r.uart = Has(t, "uart") || Has(t, "serial");

        // ---- Counts --------------------------------------------------------
        r.led_count = CountBeforeWord(t, "led", (Has(t, "led") ? 1 : 0));
        if (r.board_type == "led_blinker" && r.led_count == 0) r.led_count = 1;
        r.button_count = CountBeforeWord(t, "button", (Has(t, "button") || Has(t, "switch")) ? 1 : 0);

        // ---- Sensors -------------------------------------------------------
        const char* known_sensors[] = { "bme280","bmp280","mpu6050","dht22","ds18b20","sht31","tmp36","hc-sr04" };
        for (const char* s : known_sensors)
            if (Has(t, s)) { r.sensors.push_back(s); r.i2c = true; }

        // ---- Feature summary ----------------------------------------------
        if (r.wifi) r.features.push_back("WiFi");
        if (r.bluetooth) r.features.push_back("Bluetooth");
        if (r.usb_c) r.features.push_back("USB-C");
        else if (r.usb) r.features.push_back("USB");
        if (r.i2c) r.features.push_back("I2C");
        if (r.spi) r.features.push_back("SPI");
        if (r.uart) r.features.push_back("UART");

        return r;
    }

    std::string RequirementsEngine::Explain(const Requirements& r)
    {
        std::ostringstream ss;
        ss << "Interpreted as a '" << r.board_type << "' design";
        if (r.mcu != "none") ss << " built around the " << r.mcu;
        ss << ". Power: " << r.vin << "V in";
        if (r.needs_regulator) ss << " -> " << r.vout << "V regulated rail";
        else ss << " / " << r.vout << "V logic";
        ss << ".";
        if (r.led_count > 0) ss << " " << r.led_count << " indicator LED(s).";
        if (!r.sensors.empty())
        {
            ss << " Sensors:";
            for (const auto& s : r.sensors) ss << " " << s;
            ss << ".";
        }
        if (!r.features.empty())
        {
            ss << " Features:";
            for (const auto& f : r.features) ss << " " << f;
            ss << ".";
        }
        return ss.str();
    }
}
