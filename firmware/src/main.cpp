#include <Arduino.h>
#include <Preferences.h>
#include <Zigbee.h>
#include <cmath>
#include <cstring>

#include "Max31856Spi.h"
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
constexpr uint32_t TC_SWITCH_SETTLE_MS = 250;    // Wait >160 ms after CR1 change for fresh 4x-averaged conversion

struct ActiveReportingConfig {
  bool valid = false;
  uint16_t minInterval = 0;
  uint16_t maxInterval = 0;
  float deltaC = 0.0f;
};

ZigbeeAnalog zbTemp(Config::EP_TEMP_ANALOG);
ZigbeeBinary zbFault(Config::EP_PROBE_FAULT);
ZigbeeMultistate zbTcType(Config::EP_TC_TYPE);

Max31856Spi thermocouple(
    Config::PIN_MAX31856_SCK,
    Config::PIN_MAX31856_MISO,
    Config::PIN_MAX31856_MOSI,
    Config::PIN_MAX31856_CS,
    Config::PIN_MAX31856_DRDY,
    Config::PIN_MAX31856_FAULT);
MedianFilter3 tempFilter;
Preferences prefs;

// Active thermocouple configuration (persisted in NVS, defaulted to Type K)
ThermocoupleType activeTcType = Config::DEFAULT_TC_TYPE;
volatile bool tcTypeChangePending = false;
volatile uint16_t pendingTcZclState = 0;
bool ignoreTcCallback = false;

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

#ifdef SIMULATE_THERMOCOUPLE
constexpr uint32_t ACTIVE_SAMPLE_INTERVAL_MS = 5200; // Slightly > default 5 s minInterval to avoid ZBOSS tick jitter
constexpr float SIM_STEP_C = 10.25f;

float nextSimulatedTempC(ThermocoupleType tcType) {
  static bool initialized = false;
  static float currentC = 0.0f;
  static float direction = 1.0f;

  const ThermocoupleSpec& spec = getThermocoupleSpec(tcType);
  if (!initialized) {
    initialized = true;
    currentC = spec.minC;
    return currentC;
  }

  currentC += direction * SIM_STEP_C;
  if (currentC >= spec.maxC) {
    currentC = spec.maxC;
    direction = -1.0f;
  } else if (currentC <= spec.minC) {
    currentC = spec.minC;
    direction = 1.0f;
  }
  return currentC;
}
#else
constexpr uint32_t ACTIVE_SAMPLE_INTERVAL_MS = Config::SAMPLE_INTERVAL_MS;
#endif

ThermocoupleType loadSavedThermocoupleType() {
  if (!prefs.begin(Config::NVS_NAMESPACE, true)) {
    return Config::DEFAULT_TC_TYPE;
  }
  const uint8_t raw = prefs.getUChar(Config::NVS_KEY_TC_TYPE, static_cast<uint8_t>(Config::DEFAULT_TC_TYPE));
  prefs.end();
  return isValidThermocoupleTypeRaw(raw) ? static_cast<ThermocoupleType>(raw) : Config::DEFAULT_TC_TYPE;
}

void saveThermocoupleType(ThermocoupleType type) {
  if (!prefs.begin(Config::NVS_NAMESPACE, false)) {
    Serial.println("[NVS] Failed to open namespace for write");
    return;
  }
  prefs.putUChar(Config::NVS_KEY_TC_TYPE, static_cast<uint8_t>(type));
  prefs.end();
}

void clearSavedSettings() {
  if (prefs.begin(Config::NVS_NAMESPACE, false)) {
    prefs.clear();
    prefs.end();
  }
}

// Called inside ZBOSS FreeRTOS task: NEVER do SPI or NVS writes directly here!
void onThermocoupleTypeChanged(uint16_t state) {
  if (ignoreTcCallback) {
    return;
  }
  pendingTcZclState = state;
  tcTypeChangePending = true;
}

void syncTcTypeAttribute(ThermocoupleType type, bool report = false) {
  const uint16_t state = thermocoupleTypeToZclState(type);
  ignoreTcCallback = true;
  zbTcType.setMultistateOutput(state);
  ignoreTcCallback = false;
  if (report && Zigbee.connected() && zbTcType.bound()) {
    zbTcType.reportMultistateOutput();
  }
}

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
    setLedRgb(0, hi, hi); // Brief cyan pulse on manual/fault/config report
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
  const bool valueChanged = std::isnan(lastSetTempC) || (std::fabs(tempC - lastSetTempC) >= 0.005f);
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

void applyPendingThermocoupleType(uint32_t now) {
  if (!tcTypeChangePending) {
    return;
  }
  const uint16_t requestedState = pendingTcZclState;
  tcTypeChangePending = false;

  if (!isValidZclTcState(requestedState)) {
    Serial.printf("[ZB] Ignoring invalid thermocouple ZCL state %u (valid 1..%u); restoring %u\n",
                  requestedState, MAX31856_NUM_TC_TYPES, thermocoupleTypeToZclState(activeTcType));
    syncTcTypeAttribute(activeTcType, true);
    return;
  }

  const ThermocoupleType newType = zclStateToThermocoupleType(requestedState);
  const ThermocoupleSpec& spec = getThermocoupleSpec(newType);

  if (newType == activeTcType) {
    Serial.printf("[ZB] Thermocouple type already %s (state=%u)\n", spec.name, requestedState);
    return;
  }

  activeTcType = newType;
  saveThermocoupleType(newType);
  tempFilter.reset();
  lastSetTempC = NAN;
  latestValidTempC = NAN;
  consecutiveFaults = 0;

#ifndef SIMULATE_THERMOCOUPLE
  const bool ok = thermocouple.setThermocoupleType(newType);
  Serial.printf("[MAX31856] Switched thermocouple to %s (ZCL=%u, range %.0f..%.0f C) -> SPI %s\n",
                spec.name, requestedState, spec.minC, spec.maxC, ok ? "OK" : "VERIFY_FAILED");
#else
  Serial.printf("[SIM] Switched thermocouple to %s (ZCL=%u, range %.0f..%.0f C)\n",
                spec.name, requestedState, spec.minC, spec.maxC);
#endif

  reportFlashUntilMs = now + Config::REPORT_FLASH_MS;
  if (Zigbee.connected() && zbTcType.bound()) {
    zbTcType.reportMultistateOutput();
  }

  // Allow MAX31856 4x-averaged conversion (~160 ms) to finish, then sample promptly
  if (ACTIVE_SAMPLE_INTERVAL_MS > TC_SWITCH_SETTLE_MS) {
    lastSampleMs = now - (ACTIVE_SAMPLE_INTERVAL_MS - TC_SWITCH_SETTLE_MS);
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
      Serial.println("[BTN] BOOT held 3 s -> Clearing NVS & factory resetting Zigbee...");
      clearSavedSettings();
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
      if (Zigbee.connected() && zbTcType.bound()) {
        zbTcType.reportMultistateOutput();
      }
    }
  }
}

void sampleAndReport(uint32_t now) {
#ifdef SIMULATE_THERMOCOUPLE
  consecutiveFaults = 0;
  const float filteredC = nextSimulatedTempC(activeTcType);
  latestValidTempC = filteredC;
  Serial.printf("[SIM] %s Temperature = %.2f C\n", getThermocoupleSpec(activeTcType).name, filteredC);
#else
  const Max31856Reading reading = thermocouple.read();

  if (!reading.isOk()) {
    if (consecutiveFaults < 255) {
      consecutiveFaults++;
    }
    if (consecutiveFaults <= 3 || (consecutiveFaults % 30) == 0) {
      Serial.printf("[MAX31856] Fault (%s, SR=0x%02X, CJ=%.2f C, count=%u)\n",
                    max31856StatusName(reading.status),
                    reading.faultReg,
                    std::isnan(reading.coldJunctionC) ? -999.0f : reading.coldJunctionC,
                    consecutiveFaults);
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

  updateTemperatureAttribute(filteredC, now, recoveredFromFault && canTransmitReports(now) && zbTemp.bound());
}

} // namespace

void setup() {
  setCpuFrequencyMhz(Config::CPU_FREQ_MHZ);
  Serial.begin(115200);
  delay(500);

  activeTcType = loadSavedThermocoupleType();
  const ThermocoupleSpec& initSpec = getThermocoupleSpec(activeTcType);

#ifdef SIMULATE_THERMOCOUPLE
  Serial.printf("\n=== AF Prototyping %s v%s [SIM] (%lu MHz Zigbee 3.0 %s, %s %.0f..%.0f C) ===\n",
                Config::ZB_MODEL, Config::FW_VERSION_STR,
                static_cast<unsigned long>(getCpuFrequencyMhz()), ZB_ROLE_NAME,
                initSpec.name, initSpec.minC, initSpec.maxC);
#else
  Serial.printf("\n=== AF Prototyping %s v%s (%lu MHz Zigbee 3.0 %s, %s) ===\n",
                Config::ZB_MODEL, Config::FW_VERSION_STR,
                static_cast<unsigned long>(getCpuFrequencyMhz()), ZB_ROLE_NAME, initSpec.name);
#endif

  pinMode(Config::PIN_BOOT_BUTTON, INPUT_PULLUP);
  setLedRgb(Config::LED_BRIGHTNESS, Config::LED_BRIGHTNESS / 2, 0);

#ifndef SIMULATE_THERMOCOUPLE
  const bool spiOk = thermocouple.begin(activeTcType, Config::MAX31856_AVERAGING,
                                        Config::MAX31856_REJECT_50HZ, Config::MAX31856_CJ_OFFSET_C);
  Serial.printf("[MAX31856] Init %s (CR0=0x%02X, CR1=0x%02X, CJTO=0x%02X [%.2f C], %s)\n",
                spiOk ? "OK" : "FAILED (check SPI wiring)",
                buildMax31856Cr0(Config::MAX31856_REJECT_50HZ),
                buildMax31856Cr1(activeTcType, Config::MAX31856_AVERAGING),
                encodeMax31856Cjto(Config::MAX31856_CJ_OFFSET_C),
                Config::MAX31856_CJ_OFFSET_C,
                initSpec.name);
  if (!spiOk) {
    uint8_t regs[16] = {0};
    thermocouple.readAllRegisters(regs);
    Serial.printf("[MAX31856] Regs 00..0F:");
    for (int i = 0; i < 16; ++i) {
      Serial.printf(" %02X", regs[i]);
    }
    Serial.printf(" | DRDY(IO%d)=%d FAULT(IO%d)=%d\n",
                  Config::PIN_MAX31856_DRDY, digitalRead(Config::PIN_MAX31856_DRDY),
                  Config::PIN_MAX31856_FAULT, digitalRead(Config::PIN_MAX31856_FAULT));
  }
#endif

  // Endpoint 1: Analog Input (0x000C) float32 Celsius (-210 .. +1820 C)
  zbTemp.setManufacturerAndModel(Config::ZB_MANUFACTURER, Config::ZB_MODEL);
  zbTemp.setVersion(Config::FW_APP_VERSION);
  zbTemp.setHardwareVersion(Config::HW_VERSION);
  zbTemp.setPowerSource(ZB_POWER_SOURCE_MAINS);
  zbTemp.addAnalogInput();
  zbTemp.setAnalogInputDescription("Thermocouple (C)");
  zbTemp.setAnalogInputMinMax(Config::TEMP_MIN_C, Config::TEMP_MAX_C);
  zbTemp.setAnalogInputResolution(Config::TEMP_RESOLUTION_C);

  // Endpoint 2: Binary Input (0x000F) thermocouple fault / open-circuit alarm
  zbFault.setManufacturerAndModel(Config::ZB_MANUFACTURER, Config::ZB_MODEL);
  zbFault.setVersion(Config::FW_APP_VERSION);
  zbFault.setHardwareVersion(Config::HW_VERSION);
  zbFault.setPowerSource(ZB_POWER_SOURCE_MAINS);
  zbFault.addBinaryInput();
  zbFault.setBinaryInputDescription("Thermocouple Fault");

  // Endpoint 3: Multistate Output (0x0013) configurable thermocouple type (1=B..4=K..8=T)
  zbTcType.setManufacturerAndModel(Config::ZB_MANUFACTURER, Config::ZB_MODEL);
  zbTcType.setVersion(Config::FW_APP_VERSION);
  zbTcType.setHardwareVersion(Config::HW_VERSION);
  zbTcType.setPowerSource(ZB_POWER_SOURCE_MAINS);
  zbTcType.addMultistateOutput();
  zbTcType.setMultistateOutputApplication(ZB_MULTISTATE_APPLICATION_TYPE_OTHER_INDEX);
  zbTcType.setMultistateOutputDescription("Thermocouple Type");
  zbTcType.setMultistateOutputStates(MAX31856_NUM_TC_TYPES);
  zbTcType.onMultistateOutputChange(onThermocoupleTypeChanged);

  Zigbee.addEndpoint(&zbTemp);
  Zigbee.addEndpoint(&zbFault);
  Zigbee.addEndpoint(&zbTcType);

  Serial.printf("[ZB] Starting Zigbee 3.0 stack in %s mode...\n", ZB_ROLE_NAME);
  if (!Zigbee.begin(ZB_DEVICE_ROLE)) {
    Serial.println("[ZB] Zigbee.begin() failed! Rebooting in 2 s...");
    setLedRgb(Config::LED_BRIGHTNESS, 0, 0);
    delay(2000);
    ESP.restart();
  }

  // Configure IEEE 802.15.4 TX power (+20 dBm max on ESP32-C6 for maximum range)
  if (esp_zb_lock_acquire(portMAX_DELAY)) {
    esp_zb_set_tx_power(Config::ZB_TX_POWER_DBM);
    int8_t actualTxPower = 0;
    esp_zb_get_tx_power(&actualTxPower);
    esp_zb_lock_release();
    Serial.printf("[ZB] Radio TX power set to %d dBm (requested %d dBm)\n",
                  static_cast<int>(actualTxPower), static_cast<int>(Config::ZB_TX_POWER_DBM));
  }

  // Publish initial NVS thermocouple type (default 4 = Type K) into EP3 ZCL attribute table
  syncTcTypeAttribute(activeTcType, false);

  Serial.println("[ZB] Stack running. Hold BOOT 3 s to factory reset Zigbee & NVS.");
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
    Serial.printf("[ZB] Post-join settle complete (EP1=%d, EP2=%d, EP3=%d, TC=%s)\n",
                  zbTemp.bound() ? 1 : 0,
                  zbFault.bound() ? 1 : 0,
                  zbTcType.bound() ? 1 : 0,
                  getThermocoupleSpec(activeTcType).name);
    syncTcTypeAttribute(activeTcType, true);
    updateFault(probeFaultActive, now);
    if (!probeFaultActive && !std::isnan(latestValidTempC)) {
      updateTemperatureAttribute(latestValidTempC, now, zbTemp.bound());
    }
  }

  if (connected && postJoinInitDone && ((now - lastReportingPollMs) >= REPORTING_POLL_MS)) {
    lastReportingPollMs = now;
    pollAndLogReportingConfig();
  }

  applyPendingThermocoupleType(now);
  handleBootButton(now);

  if ((now - lastSampleMs) >= ACTIVE_SAMPLE_INTERVAL_MS) {
    lastSampleMs = now;
    sampleAndReport(now);
  }

  updateStatusLed(now, connected);
  delay(20);
}
