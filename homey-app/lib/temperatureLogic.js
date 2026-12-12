'use strict';

const DEFAULT_REPORTING = Object.freeze({
  minInterval: 5,
  maxInterval: 60,
  deltaTemp: 0.5,
});

/**
 * Apply calibration offset and round to MAX6675 0.25 C resolution.
 * Returns null if input is not a finite number.
 */
function parseTemperatureC(rawCelsius, offsetC = 0) {
  if (typeof rawCelsius !== 'number' || !Number.isFinite(rawCelsius)) {
    return null;
  }
  const safeOffset = (typeof offsetC === 'number' && Number.isFinite(offsetC)) ? offsetC : 0;
  return Math.round((rawCelsius + safeOffset) * 4) / 4;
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
  if (!Number.isFinite(deltaTemp) || deltaTemp < 0.25 || deltaTemp > 50) {
    return { valid: false, reason: 'invalid_delta' };
  }

  return {
    valid: true,
    minInterval: Math.round(minInterval),
    maxInterval: Math.round(maxInterval),
    deltaTemp: Math.round(deltaTemp * 4) / 4,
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
  parseTemperatureC,
  validateReportingSettings,
  isTemperatureHigher,
  isTemperatureLower,
};
