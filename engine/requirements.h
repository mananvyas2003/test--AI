#pragma once
// ============================================================================
//  requirements.h
//  Prompt understanding: converts a free-text prompt into a structured,
//  deterministic Requirements record that the generator can act on.
//
//  This is a rule/keyword driven analyzer (no external API needed) and is the
//  natural seam where an LLM extractor can later be plugged in: it only has to
//  fill the same Requirements struct.
// ============================================================================

#include <string>
#include <vector>

namespace pcb
{
    struct Requirements
    {
        std::string raw_prompt;

        // High-level board archetype selected from the prompt.
        // "esp32_node" | "arduino_uno_mini" | "rp2040" | "led_blinker"
        // | "power_supply" | "sensor_node" | "generic"
        std::string board_type = "generic";

        // Main controller, if any: "ESP32" | "ATmega328P" | "RP2040" | "STM32" | "none"
        std::string mcu = "none";

        double vin = 5.0;    // input supply (V)
        double vout = 3.3;   // logic rail (V)
        double load_current_a = 0.5;

        int led_count = 0;
        int button_count = 0;

        bool usb = false;
        bool usb_c = false;
        bool needs_regulator = false;
        bool needs_decoupling = true;
        bool wifi = false;
        bool bluetooth = false;
        bool i2c = false;
        bool spi = false;
        bool uart = false;

        std::vector<std::string> sensors;   // e.g. "BME280", "MPU6050"
        std::vector<std::string> features;  // free-form recognized features

        std::string fab = "JLCPCB-2Layer";
    };

    class RequirementsEngine
    {
    public:
        // Parse a prompt into structured requirements.
        static Requirements Parse(const std::string& prompt);

        // A short human-readable interpretation of what was understood.
        static std::string Explain(const Requirements& r);
    };
}
