#include <Arduino.h>
#include <Zigbee.h>
#include <cmath>
#include <cstring>

#include "Max6675Spi.h"
#include "config.h"

#if defined(ZIGBEE_MODE_ZCZR)
constexpr zigbee_role_t ZB_DEVICE_ROLE = ZIGBEE_ROUTER;
constexpr const char* ZB_ROLE_NAME = "ROUTER";
#elif defined(ZIGBEE_MODE_ED)
constexpr zigbee_role_t ZB_DEVICE_ROLE = ZIGBEE_END_DEVICE;
constexpr const char* ZB_ROLE_NAME = "END_DEVICE";
#else
#error "Either ZIGBEE_MODE_ZCZR or ZIGBEE_MODE_ED must be defined!"
#endif

namespace {

constexpr uint32_t JOIN_SETTLE_MS = 10000;       // Wait 10 s after join so coordinator interview/binding finishes
constexpr uint32_t REPORTING_POLL_MS = 2000;     // Check ZBOSS reporting table for live Homey config changes

#ifdef SIMULATE_THERMOCOUPLE
constexpr uint32_t ACTIVE_SAMPLE_INTERVAL_MS = 5200; // Slightly > default 5 s minInterval to avoid ZBOSS tick jitter
constexpr float SIM_STEP_C = 10.25f;

float nextSimulatedTempC() {
  static bool initialized = false;
  static float currentC = Config::TEMP_MIN_C;
  static float direction = 1.0f;

  if (!initialized) {
    initialized = true;
    return currentC;
  }

  currentC += direction * SIM_STEP_C;
  if (currentC >= Config::TEMP_MAX_C) {
    currentC = Config::TEMP_MAX_C;
    direction = -1.0f;
  } else if (currentC <= Config::TEMP_MIN_C) {
    currentC = Config::TEMP_MIN_C;
    direction = 1.0f;
  }
  return currentC;
}
#else
constexpr uint32_t ACTIVE_SAMPLE_INTERVAL_MS = Config::SAMPLE_INTERVAL_MS;
#endif

struct ActiveReportingConfig {
  bool valid = false;
  uint16_t minInterval = 0;
  uint16_t maxInterval = 0;
  float deltaC = 0.0f;
};

ZigbeeAnalog zbTemp(Config::EP_TEMP_ANALOG);
ZigbeeBinary zbFault(Config::EP_PROBE_FAULT);
Max6675Spi thermocouple(Config::PIN_MAX6675_SCK, Config::PIN_MAX6675_MISO, Config::PIN_MAX6675_CS);
MedianFilter3 tempFilter;

// Sensor & reporting state
float lastSetTempC = NAN;
float latestValidTempC = NAN;
bool probeFaultActive = false;
bool hasReportedFault = false;
uint8_t consecutiveFaults = 0;

uint32_t connectedAtMs = 0;
bool postJoinInitDone = false;
uint32_t lastSampleMs = 0;
uint32_t lastReportingPollMs = 0;
uint32_t reportFlashUntilMs = 0;
ActiveReportingConfig lastSeenReporting{};

// Button state
bool buttonWasPressed = false;
uint32_t buttonPressedAtMs = 0;
bool factoryResetTriggered = false;

void setLedRgb(uint8_t r, uint8_t g, uint8_t b) {
  rgbLedWrite(Config::STATUS_LED_PIN, r, g, b);
}

void updateStatusLed(uint32_t now, bool zbConnected) {
  constexpr uint8_t hi = Config::LED_BRIGHTNESS;
  constexpr uint8_t dim = Config::LED_BRIGHTNESS / 3;

  if (factoryResetTriggered) {
    setLedRgb(hi, 0, hi); // Solid purple
    return;
  }

  if (now < reportFlashUntilMs) {
    setLedRgb(0, hi, hi); // Brief cyan pulse on manual/fault report
    return;
  }

  if (!zbConnected) {
    const bool on = ((now / 500) % 2) == 0;
    setLedRgb(on ? hi : 0, on ? (hi / 2) : 0, 0);
    return;
  }

  if (probeFaultActive) {
    const bool on = ((now / 350) % 2) == 0;
    setLedRgb(on ? hi : 0, 0, 0);
    return;
  }

  setLedRgb(0, dim, 0);
}

bool canTransmitReports(uint32_t now) {
  return Zigbee.connected() && (connectedAtMs != 0) && ((now - connectedAtMs) >= JOIN_SETTLE_MS);
}

ActiveReportingConfig readActiveTempReporting() {
  ActiveReportingConfig cfg{};
  const esp_zb_zcl_attr_location_info_t attr_info = {
    .endpoint_id = Config::EP_TEMP_ANALOG,
    .cluster_id = ESP_ZB_ZCL_CLUSTER_ID_ANALOG_INPUT,
    .cluster_role = ESP_ZB_ZCL_CLUSTER_SERVER_ROLE,
    .manuf_code = ESP_ZB_ZCL_ATTR_NON_MANUFACTURER_SPECIFIC,
    .attr_id = ESP_ZB_ZCL_ATTR_ANALOG_INPUT_PRESENT_VALUE_ID,
  };

  if (esp_zb_lock_acquire(portMAX_DELAY)) {
    esp_zb_zcl_reporting_info_t* info = esp_zb_zcl_find_reporting_info(attr_info);
    if (info != nullptr) {
      cfg.valid = true;
      cfg.minInterval = info->u.send_info.min_interval;
      cfg.maxInterval = info->u.send_info.max_interval;
      cfg.deltaC = info->u.send_info.delta.f32;
    }
    esp_zb_lock_release();
  }
  return cfg;
}

// Seed default ZCL float32 reporting ONLY if unconfigured or missing delta.f32.
// Uses delta.f32 directly (avoiding Arduino-ESP32 3.3.9's delta.s32 integer truncation bug).
void ensureDefaultTempReporting() {
  ActiveReportingConfig current = readActiveTempReporting();
  if (current.valid && current.maxInterval > 0 && current.deltaC > 0.001f) {
    return;
  }

  const uint16_t minInt = (current.valid && current.minInterval > 0)
                              ? current.minInterval
                              : static_cast<uint16_t>(Config::REPORT_MIN_INTERVAL_MS / 1000);
  const uint16_t maxInt = (current.valid && current.maxInterval > 0)
                              ? current.maxInterval
                              : static_cast<uint16_t>(Config::REPORT_MAX_INTERVAL_MS / 1000);

  esp_zb_zcl_reporting_info_t info;
  std::memset(&info, 0, sizeof(info));
  info.direction = ESP_ZB_ZCL_CMD_DIRECTION_TO_SRV;
  info.ep = Config::EP_TEMP_ANALOG;
  info.cluster_id = ESP_ZB_ZCL_CLUSTER_ID_ANALOG_INPUT;
  info.cluster_role = ESP_ZB_ZCL_CLUSTER_SERVER_ROLE;
  info.attr_id = ESP_ZB_ZCL_ATTR_ANALOG_INPUT_PRESENT_VALUE_ID;
  info.u.send_info.min_interval = minInt;
  info.u.send_info.max_interval = maxInt;
  info.u.send_info.def_min_interval = minInt;
  info.u.send_info.def_max_interval = maxInt;
  info.u.send_info.delta.f32 = Config::REPORT_DELTA_C;
  info.dst.profile_id = ESP_ZB_AF_HA_PROFILE_ID;
  info.manuf_code = ESP_ZB_ZCL_ATTR_NON_MANUFACTURER_SPECIFIC;

  if (esp_zb_lock_acquire(portMAX_DELAY)) {
    const esp_err_t err = esp_zb_zcl_update_reporting_info(&info);
    esp_zb_lock_release();
    if (err != ESP_OK) {
      Serial.printf("[ZB] Failed to seed default reporting info: 0x%x\n", err);
    }
  }
}

void pollAndLogReportingConfig() {
  const ActiveReportingConfig cfg = readActiveTempReporting();
  if (!cfg.valid) {
    return;
  }
  const bool changed = !lastSeenReporting.valid ||
                       cfg.minInterval != lastSeenReporting.minInterval ||
                       cfg.maxInterval != lastSeenReporting.maxInterval ||
                       std::fabs(cfg.deltaC - lastSeenReporting.deltaC) > 0.001f;
  if (changed) {
    lastSeenReporting = cfg;
    Serial.printf("[ZB] Active reporting config: min=%us, max=%us, delta=%.2f C\n",
                  cfg.minInterval, cfg.maxInterval, cfg.deltaC);
  }
}

void updateTemperatureAttribute(float tempC, uint32_t now, bool forceReport = false) {
  // Updating the ZCL attribute lets ZBOSS's native reporting engine evaluate
  // Homey's configured min_interval, max_interval, and delta.f32 automatically.
  const bool valueChanged = std::isnan(lastSetTempC) || (std::fabs(tempC - lastSetTempC) >= 0.01f);
  if (valueChanged || forceReport) {
    zbTemp.setAnalogInput(tempC);
    lastSetTempC = tempC;
  }

  if (forceReport && Zigbee.connected()) {
    if (zbTemp.reportAnalogInput()) {
      reportFlashUntilMs = now + Config::REPORT_FLASH_MS;
      Serial.printf("[ZB] Forced temperature report: %.2f C\n", tempC);
    }
  }
}

void updateFault(bool fault, uint32_t now, bool forceReport = false) {
  zbFault.setBinaryInput(fault);
  hasReportedFault = true;

  if ((forceReport && Zigbee.connected()) || (canTransmitReports(now) && zbFault.bound())) {
    if (zbFault.reportBinaryInput()) {
      reportFlashUntilMs = now + Config::REPORT_FLASH_MS;
      Serial.printf("[ZB] Reported probe fault: %s\n", fault ? "TRUE (disconnected/error)" : "FALSE (ok)");
    }
  } else {
    Serial.printf("[ZB] Updated probe fault attribute: %s (bound=%d)\n",
                  fault ? "TRUE" : "FALSE", zbFault.bound() ? 1 : 0);
  }
}

void handleBootButton(uint32_t now) {
  const bool pressed = (digitalRead(Config::PIN_BOOT_BUTTON) == LOW);

  if (pressed && !buttonWasPressed) {
    buttonWasPressed = true;
    buttonPressedAtMs = now;
  } else if (pressed && buttonWasPressed && !factoryResetTriggered) {
    if ((now - buttonPressedAtMs) >= Config::FACTORY_RESET_HOLD_MS) {
      factoryResetTriggered = true;
      updateStatusLed(now, false);
      Serial.println("[BTN] BOOT held 3 s -> Factory resetting Zigbee NVRAM & rebooting...");
      delay(300);
      Zigbee.factoryReset();
    }
  } else if (!pressed && buttonWasPressed) {
    const uint32_t heldMs = now - buttonPressedAtMs;
    buttonWasPressed = false;
    if (!factoryResetTriggered && heldMs >= Config::BUTTON_DEBOUNCE_MS) {
      Serial.println("[BTN] Short press -> Forcing immediate Zigbee report");
      updateFault(probeFaultActive, now, true);
      if (!probeFaultActive && !std::isnan(latestValidTempC)) {
        updateTemperatureAttribute(latestValidTempC, now, true);
      }
    }
  }
}

void sampleAndReport(uint32_t now) {
#ifdef SIMULATE_THERMOCOUPLE
  consecutiveFaults = 0;
  const float filteredC = nextSimulatedTempC();
  latestValidTempC = filteredC;
  Serial.printf("[SIM] Temperature = %.2f C\n", filteredC);
#else
  const Max6675Reading reading = thermocouple.read();

  if (!reading.isOk()) {
    if (consecutiveFaults < 255) {
      consecutiveFaults++;
    }
    if (consecutiveFaults <= 3 || (consecutiveFaults % 30) == 0) {
      Serial.printf("[MAX6675] Fault (%s, raw=0x%04X, count=%u)\n",
                    reading.status == Max6675Status::OpenThermocouple ? "OPEN_TC" : "SPI_ERR",
                    reading.raw, consecutiveFaults);
    }

    if (consecutiveFaults >= Config::FAULT_DEBOUNCE_COUNT && (!probeFaultActive || !hasReportedFault)) {
      probeFaultActive = true;
      tempFilter.reset();
      updateFault(true, now);
    }
    return;
  }

  // Healthy reading
  consecutiveFaults = 0;
  const float filteredC = tempFilter.update(reading.celsius);
  latestValidTempC = filteredC;
#endif

  const bool recoveredFromFault = probeFaultActive || !hasReportedFault;
  if (recoveredFromFault) {
    probeFaultActive = false;
    updateFault(false, now);
  }

  // Push into ZBOSS attribute table; ZBOSS automatically handles min/max/delta reporting
  updateTemperatureAttribute(filteredC, now, recoveredFromFault && canTransmitReports(now) && zbTemp.bound());
}

} // namespace

void setup() {
  Serial.begin(115200);
  delay(500);
#ifdef SIMULATE_THERMOCOUPLE
  Serial.printf("\n=== KTypeZigbee [SIMULATION MODE] (ESP32-C6 Zigbee 3.0 %s, 0..1023.75 C) ===\n", ZB_ROLE_NAME);
#else
  Serial.printf("\n=== KTypeZigbee (ESP32-C6 Zigbee 3.0 %s + MAX6675) ===\n", ZB_ROLE_NAME);
#endif

  pinMode(Config::PIN_BOOT_BUTTON, INPUT_PULLUP);
  setLedRgb(Config::LED_BRIGHTNESS, Config::LED_BRIGHTNESS / 2, 0);

#ifndef SIMULATE_THERMOCOUPLE
  thermocouple.begin();
#endif

  // Endpoint 1: Analog Input (0x000C) float32 Celsius (supports 0 .. 1023.75 C)
  zbTemp.setManufacturerAndModel(Config::ZB_MANUFACTURER, Config::ZB_MODEL);
  zbTemp.setPowerSource(ZB_POWER_SOURCE_MAINS);
  zbTemp.addAnalogInput();
  zbTemp.setAnalogInputDescription("K-Type Thermocouple (C)");
  zbTemp.setAnalogInputMinMax(Config::TEMP_MIN_C, Config::TEMP_MAX_C);
  zbTemp.setAnalogInputResolution(Config::TEMP_RESOLUTION_C);

  // Endpoint 2: Binary Input (0x000F) thermocouple fault / open-circuit alarm
  zbFault.setManufacturerAndModel(Config::ZB_MANUFACTURER, Config::ZB_MODEL);
  zbFault.setPowerSource(ZB_POWER_SOURCE_MAINS);
  zbFault.addBinaryInput();
  zbFault.setBinaryInputDescription("Thermocouple Fault");

  Zigbee.addEndpoint(&zbTemp);
  Zigbee.addEndpoint(&zbFault);

  Serial.printf("[ZB] Starting Zigbee 3.0 stack in %s mode...\n", ZB_ROLE_NAME);
  if (!Zigbee.begin(ZB_DEVICE_ROLE)) {
    Serial.println("[ZB] Zigbee.begin() failed! Rebooting in 2 s...");
    setLedRgb(Config::LED_BRIGHTNESS, 0, 0);
    delay(2000);
    ESP.restart();
  }

  Serial.println("[ZB] Stack running. Hold BOOT 3 s to factory reset Zigbee pairing.");
  delay(250);
}

void loop() {
  static bool wasConnected = false;
  const uint32_t now = millis();
  const bool connected = Zigbee.connected();

  if (connected && !wasConnected) {
    wasConnected = true;
    connectedAtMs = now;
    postJoinInitDone = false;
    lastSeenReporting.valid = false;
    Serial.println("[ZB] Connected to Zigbee network! Waiting for coordinator settle...");
  } else if (!connected && wasConnected) {
    wasConnected = false;
    connectedAtMs = 0;
    postJoinInitDone = false;
    Serial.println("[ZB] Disconnected from Zigbee network; waiting to rejoin...");
  }

  if (connected && !postJoinInitDone && ((now - connectedAtMs) >= JOIN_SETTLE_MS)) {
    postJoinInitDone = true;
    ensureDefaultTempReporting();
    pollAndLogReportingConfig();
    Serial.printf("[ZB] Post-join settle complete (EP1 bound=%d, EP2 bound=%d)\n",
                  zbTemp.bound() ? 1 : 0, zbFault.bound() ? 1 : 0);
    updateFault(probeFaultActive, now);
    if (!probeFaultActive && !std::isnan(latestValidTempC)) {
      updateTemperatureAttribute(latestValidTempC, now, zbTemp.bound());
    }
  }

  if (connected && postJoinInitDone && ((now - lastReportingPollMs) >= REPORTING_POLL_MS)) {
    lastReportingPollMs = now;
    pollAndLogReportingConfig();
  }

  handleBootButton(now);

  if ((now - lastSampleMs) >= ACTIVE_SAMPLE_INTERVAL_MS) {
    lastSampleMs = now;
    sampleAndReport(now);
  }

  updateStatusLed(now, connected);
  delay(20);
}
