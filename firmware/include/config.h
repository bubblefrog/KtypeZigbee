#pragma once

#include <stdint.h>
#include "Max31856Parser.h"

namespace Config {

// Zigbee Basic Cluster identity (must match homey-app/drivers/afp_tc1/driver.compose.json)
constexpr const char* ZB_MANUFACTURER = "afprototyping";
constexpr const char* ZB_MODEL        = "AFP-TC1";
constexpr const char* FW_VERSION_STR  = "1.0.0";
constexpr uint8_t FW_APP_VERSION      = 1; // ZCL Basic Cluster ApplicationVersion
constexpr uint8_t HW_VERSION          = 2; // ZCL Basic Cluster HWVersion (Rev 2.2 PCB)

// Zigbee IEEE 802.15.4 radio TX power (ESP32-C6 hardware max is +20 dBm for maximum range)
constexpr int8_t ZB_TX_POWER_DBM = 20;

// ESP32-C6 CPU frequency (80 MHz reduces self-heating vs 160 MHz while keeping Zigbee Router active)
constexpr uint32_t CPU_FREQ_MHZ = 80;

// Zigbee Endpoints
constexpr uint8_t EP_TEMP_ANALOG = 1;  // ZCL Analog Input (0x000C), float32 Celsius
constexpr uint8_t EP_PROBE_FAULT = 2;  // ZCL Binary Input (0x000F), bool probe/SPI fault
constexpr uint8_t EP_TC_TYPE     = 3;  // ZCL Multistate Output (0x0013), uint16 1..8 (1=B..4=K..8=T)

// Rev 2.2 PCB (Waveshare ESP32-C6-Zero <-> MAX31856MUD+) SPI & status pins
constexpr int PIN_MAX31856_SCK   = 21; // U1 Pin 10 <-> U2 Pin 11
constexpr int PIN_MAX31856_MISO  = 20; // U1 Pin 11 (SDO) <-> U2 Pin 12
constexpr int PIN_MAX31856_MOSI  = 19; // U1 Pin 12 (SDI) <-> U2 Pin 13
constexpr int PIN_MAX31856_CS    = 18; // U1 Pin 9  (/CS, 10k pull-up R3) <-> U2 Pin 14
constexpr int PIN_MAX31856_DRDY  = 22; // U1 Pin 7  (/DRDY, active-low) <-> U2 Pin 10
constexpr int PIN_MAX31856_FAULT = 14; // U1 Pin 13 (/FAULT, active-low) <-> U2 Pin 16

// Onboard Waveshare ESP32-C6-Zero peripherals
constexpr int STATUS_LED_PIN  = 8; // Built-in WS2812 RGB LED
constexpr int PIN_BOOT_BUTTON = 9; // Built-in BOOT button (active-low)

// MAX31856MUD+ configuration & overall measurement envelope
constexpr ThermocoupleType DEFAULT_TC_TYPE = ThermocoupleType::K; // Default K-Type (ZCL state 4)
constexpr Max31856Averaging MAX31856_AVERAGING = Max31856Averaging::Avg4;
constexpr bool MAX31856_REJECT_50HZ = true; // 50 Hz mains noise filter (Europe)
constexpr float MAX31856_CJ_OFFSET_C = -7.75f; // Hardware CJTO trim (-8.0..+7.9375 C in 0.0625 C steps)

constexpr float TEMP_MIN_C        = -210.0f;
constexpr float TEMP_MAX_C        = 1820.0f;
constexpr float TEMP_RESOLUTION_C = 0.0078125f; // 19-bit linearized ADC (1/128 C)

// Persistent NVS storage
constexpr const char* NVS_NAMESPACE   = "afp_tc1";
constexpr const char* NVS_KEY_TC_TYPE = "tc_type";

// Sampling, filtering & Zigbee reporting policy
constexpr uint32_t SAMPLE_INTERVAL_MS     = 1000;  // Poll MAX31856 every 1 s (>160 ms 4-sample avg)
constexpr uint32_t REPORT_MIN_INTERVAL_MS = 5000;  // Default minimum 5 s between delta reports
constexpr uint32_t REPORT_MAX_INTERVAL_MS = 60000; // Default heartbeat report every 60 s
constexpr float REPORT_DELTA_C            = 0.5f;  // Default trigger when |delta| >= 0.5 C
constexpr uint8_t FAULT_DEBOUNCE_COUNT    = 2;     // Consecutive bad reads before raising fault

// Button & LED UX
constexpr uint32_t BUTTON_DEBOUNCE_MS    = 50;
constexpr uint32_t FACTORY_RESET_HOLD_MS = 3000; // Hold BOOT 3 s to factory-reset Zigbee & NVS
constexpr uint32_t REPORT_FLASH_MS       = 120;  // Non-blocking cyan LED pulse on report
constexpr uint8_t LED_BRIGHTNESS         = 24;   // Gentle brightness (0-255)

} // namespace Config
