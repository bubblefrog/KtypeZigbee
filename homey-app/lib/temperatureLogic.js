'use strict';

const DEFAULT_REPORTING = Object.freeze({
  minInterval: 5,
  maxInterval: 60,
  deltaTemp: 0.5,
});

// 1-based ZCL Multistate Output (0x0013) presentValue <-> MAX31856 CR1[3:0] + 1
const THERMOCOUPLE_TYPES = Object.freeze({
  B: 1,
  E: 2,
  J: 3,
  K: 4, // Default
  N: 5,
  R: 6,
  S: 7,
  T: 8,
});

const ZCL_STATE_TO_THERMOCOUPLE = Object.freeze(
  Object.fromEntries(Object.entries(THERMOCOUPLE_TYPES).map(([type, state]) => [state, type])),
);

const DEFAULT_THERMOCOUPLE_TYPE = 'K';

/**
 * Convert a Homey thermocouple type code ('B'..'T') to ZCL Multistate Output state (1..8).
 * Returns null if invalid.
 */
function thermocoupleTypeToZclState(type) {
  if (typeof type !== 'string') return null;
  const key = type.trim().toUpperCase();
  return Object.prototype.hasOwnProperty.call(THERMOCOUPLE_TYPES, key)
    ? THERMOCOUPLE_TYPES[key]
    : null;
}

/**
 * Convert a ZCL Multistate Output state (1..8) to a thermocouple type code ('B'..'T').
 * Returns null if out of range.
 */
function zclStateToThermocoupleType(state) {
  const num = Number(state);
  if (!Number.isInteger(num)) return null;
  return ZCL_STATE_TO_THERMOCOUPLE[num] || null;
}

/**
 * Apply calibration offset and round to 0.01 C display precision (MAX31856 19-bit ADC = 0.0078125 C).
 * Supports full negative and high-temperature ranges (-210 to 1820 C).
 * Returns null if input is not a finite number.
 */
function parseTemperatureC(rawCelsius, offsetC = 0) {
  if (typeof rawCelsius !== 'number' || !Number.isFinite(rawCelsius)) {
    return null;
  }
  const safeOffset = (typeof offsetC === 'number' && Number.isFinite(offsetC)) ? offsetC : 0;
  return Math.round((rawCelsius + safeOffset) * 100) / 100;
}

/**
 * Validate and normalize Zigbee Analog Input reporting settings.
 * Returns { valid: true, minInterval, maxInterval, deltaTemp } or { valid: false, reason }.
 */
function validateReportingSettings(raw = {}) {
  const minInterval = Number(raw.report_min_interval ?? raw.minInterval ?? DEFAULT_REPORTING.minInterval);
  const maxInterval = Number(raw.report_max_interval ?? raw.maxInterval ?? DEFAULT_REPORTING.maxInterval);
  const deltaTemp = Number(raw.report_delta_temp ?? raw.deltaTemp ?? DEFAULT_REPORTING.deltaTemp);

  if (!Number.isFinite(minInterval) || minInterval < 1 || minInterval > 3600) {
    return { valid: false, reason: 'invalid_interval' };
  }
  if (!Number.isFinite(maxInterval) || maxInterval < 5 || maxInterval > 3600) {
    return { valid: false, reason: 'invalid_interval' };
  }
  if (minInterval > maxInterval) {
    return { valid: false, reason: 'invalid_interval' };
  }
  if (!Number.isFinite(deltaTemp) || deltaTemp < 0.1 || deltaTemp > 50) {
    return { valid: false, reason: 'invalid_delta' };
  }

  return {
    valid: true,
    minInterval: Math.round(minInterval),
    maxInterval: Math.round(maxInterval),
    deltaTemp: Math.round(deltaTemp * 100) / 100,
  };
}

/**
 * Evaluate Flow condition: temperature_higher.
 * Returns false if probe fault is active or current temperature is unavailable.
 */
function isTemperatureHigher(currentTempC, thresholdC, probeFault = false) {
  if (probeFault) return false;
  if (typeof currentTempC !== 'number' || !Number.isFinite(currentTempC)) return false;
  if (typeof thresholdC !== 'number' || !Number.isFinite(thresholdC)) return false;
  return currentTempC > thresholdC;
}

/**
 * Evaluate Flow condition: temperature_lower.
 * Returns false if probe fault is active or current temperature is unavailable.
 */
function isTemperatureLower(currentTempC, thresholdC, probeFault = false) {
  if (probeFault) return false;
  if (typeof currentTempC !== 'number' || !Number.isFinite(currentTempC)) return false;
  if (typeof thresholdC !== 'number' || !Number.isFinite(thresholdC)) return false;
  return currentTempC < thresholdC;
}

module.exports = {
  DEFAULT_REPORTING,
  THERMOCOUPLE_TYPES,
  DEFAULT_THERMOCOUPLE_TYPE,
  thermocoupleTypeToZclState,
  zclStateToThermocoupleType,
  parseTemperatureC,
  validateReportingSettings,
  isTemperatureHigher,
  isTemperatureLower,
};
