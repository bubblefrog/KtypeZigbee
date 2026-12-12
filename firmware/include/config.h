#pragma once

#include <stdint.h>

namespace Config {

// Zigbee Basic Cluster identity (must match homey-app driver.compose.json)
constexpr const char* ZB_MANUFACTURER = "DIY";
constexpr const char* ZB_MODEL = "KTypeZigbee-C6";

// Zigbee Endpoints
constexpr uint8_t EP_TEMP_ANALOG = 1;  // ZCL Analog Input (0x000C), float32 Celsius
constexpr uint8_t EP_PROBE_FAULT = 2;  // ZCL Binary Input (0x000F), bool open/SPI fault

// ESP32-C6-DevKitC-1 default FSPI (SPI2) pins (all non-strapping GPIOs)
constexpr int PIN_MAX6675_SCK = 21;
constexpr int PIN_MAX6675_MISO = 20;
constexpr int PIN_MAX6675_CS = 18;

// Onboard ESP32-C6-DevKitC-1 peripherals
constexpr int STATUS_LED_PIN = 8;  // Built-in WS2812 RGB LED (PIN_RGB_LED)
constexpr int PIN_BOOT_BUTTON = 9; // Built-in BOOT button (active-low)

// MAX6675 range & resolution
constexpr float TEMP_MIN_C = 0.0f;
constexpr float TEMP_MAX_C = 1023.75f;
constexpr float TEMP_RESOLUTION_C = 0.25f;

// Sampling, filtering & Zigbee reporting policy
constexpr uint32_t SAMPLE_INTERVAL_MS = 1000;       // Poll MAX6675 every 1 s (>220 ms conversion)
constexpr uint32_t REPORT_MIN_INTERVAL_MS = 5000;   // Minimum 5 s between delta reports
constexpr uint32_t REPORT_MAX_INTERVAL_MS = 60000;  // Heartbeat report every 60 s
constexpr float REPORT_DELTA_C = 0.5f;              // Trigger report when |delta| >= 0.5 C
constexpr uint8_t FAULT_DEBOUNCE_COUNT = 2;         // Consecutive bad reads before raising fault

// Button & LED UX
constexpr uint32_t BUTTON_DEBOUNCE_MS = 50;
constexpr uint32_t FACTORY_RESET_HOLD_MS = 3000;    // Hold BOOT 3 s to factory-reset Zigbee
constexpr uint32_t REPORT_FLASH_MS = 120;           // Non-blocking cyan LED pulse on report
constexpr uint8_t LED_BRIGHTNESS = 24;              // Gentle brightness (0-255)

} // namespace Config
