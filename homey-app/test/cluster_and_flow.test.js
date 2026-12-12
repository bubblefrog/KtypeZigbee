'use strict';

const fs = require('node:fs');
const path = require('node:path');
const test = require('node:test');
const assert = require('node:assert/strict');
const { CLUSTER, Cluster, ZCLDataTypes } = require('zigbee-clusters');
const {
  parseTemperatureC,
  validateReportingSettings,
  isTemperatureHigher,
  isTemperatureLower,
} = require('../lib/temperatureLogic');

const APP_ROOT = path.resolve(__dirname, '..');

function assertLocalizedEnSv(obj, label) {
  assert.equal(typeof obj, 'object', `${label} must be an object`);
  assert.equal(typeof obj.en, 'string', `${label}.en must be a string`);
  assert.ok(obj.en.trim().length > 0, `${label}.en must be non-empty`);
  assert.equal(typeof obj.sv, 'string', `${label}.sv must be a string`);
  assert.ok(obj.sv.trim().length > 0, `${label}.sv must be non-empty`);
}

function collectLocalizedNodes(node, prefix, out = []) {
  if (!node || typeof node !== 'object') return out;
  if (Array.isArray(node)) {
    node.forEach((item, idx) => collectLocalizedNodes(item, `${prefix}[${idx}]`, out));
    return out;
  }
  if (Object.prototype.hasOwnProperty.call(node, 'en')) {
    out.push({ path: prefix, value: node });
    return out;
  }
  for (const [k, v] of Object.entries(node)) {
    collectLocalizedNodes(v, `${prefix}.${k}`, out);
  }
  return out;
}

test('zigbee-clusters provides built-in ANALOG_INPUT (0x000C) float32 presentValue', () => {
  assert.equal(CLUSTER.ANALOG_INPUT.ID, 12);
  assert.equal(CLUSTER.ANALOG_INPUT.NAME, 'analogInput');
  const cls = Cluster.getCluster('analogInput');
  assert.ok(cls);
  assert.equal(cls.ATTRIBUTES.presentValue.id, 0x0055);
  assert.equal(cls.ATTRIBUTES.presentValue.type, ZCLDataTypes.single);
});

test('zigbee-clusters provides built-in BINARY_INPUT (0x000F) bool presentValue', () => {
  assert.equal(CLUSTER.BINARY_INPUT.ID, 15);
  assert.equal(CLUSTER.BINARY_INPUT.NAME, 'binaryInput');
  const cls = Cluster.getCluster('binaryInput');
  assert.ok(cls);
  assert.equal(cls.ATTRIBUTES.presentValue.id, 0x0055);
  assert.equal(cls.ATTRIBUTES.presentValue.type, ZCLDataTypes.bool);
});

test('parseTemperatureC handles full K-type range (0-1023.75 C), offsets, and rounding', () => {
  assert.equal(parseTemperatureC(25.25), 25.25);
  assert.equal(parseTemperatureC(327.75), 327.75); // Above ZCL 0x0402 limit
  assert.equal(parseTemperatureC(850.5, -1.25), 849.25);
  assert.equal(parseTemperatureC(1023.75), 1023.75);
  assert.equal(parseTemperatureC(100.12), 100.0);
  assert.equal(parseTemperatureC(100.13), 100.25);
  assert.equal(parseTemperatureC(NaN), null);
  assert.equal(parseTemperatureC(Infinity), null);
  assert.equal(parseTemperatureC('100'), null);
});

test('validateReportingSettings validates intervals, delta precision, and min <= max', () => {
  assert.deepEqual(validateReportingSettings(), {
    valid: true,
    minInterval: 5,
    maxInterval: 60,
    deltaTemp: 0.5,
  });

  assert.deepEqual(
    validateReportingSettings({
      report_min_interval: 10,
      report_max_interval: 30,
      report_delta_temp: 1.25,
    }),
    {
      valid: true,
      minInterval: 10,
      maxInterval: 30,
      deltaTemp: 1.25,
    },
  );

  assert.equal(
    validateReportingSettings({
      report_min_interval: 120,
      report_max_interval: 60,
      report_delta_temp: 0.5,
    }).valid,
    false,
  );

  assert.equal(
    validateReportingSettings({
      report_min_interval: 5,
      report_max_interval: 60,
      report_delta_temp: 0.1,
    }).valid,
    false,
  );
});

test('isTemperatureHigher evaluates float comparisons accurately and guards probe faults', () => {
  assert.equal(isTemperatureHigher(450.25, 450.0, false), true);
  assert.equal(isTemperatureHigher(450.0, 450.0, false), false);
  assert.equal(isTemperatureHigher(449.75, 450.0, false), false);
  assert.equal(isTemperatureHigher(100.25, 100.5, false), false);
  assert.equal(isTemperatureHigher(100.75, 100.5, false), true);
  assert.equal(isTemperatureHigher(500.0, 100.0, true), false);
  assert.equal(isTemperatureHigher(null, 100.0, false), false);
});

test('isTemperatureLower evaluates float comparisons accurately and guards probe faults', () => {
  assert.equal(isTemperatureLower(99.75, 100.0, false), true);
  assert.equal(isTemperatureLower(100.0, 100.0, false), false);
  assert.equal(isTemperatureLower(100.25, 100.0, false), false);
  assert.equal(isTemperatureLower(100.25, 100.5, false), true);
  assert.equal(isTemperatureLower(100.75, 100.5, false), false);
  assert.equal(isTemperatureLower(20.0, 100.0, true), false);
  assert.equal(isTemperatureLower(null, 100.0, false), false);
});

test('every Homey manifest string and locale key includes Swedish (sv) translation', () => {
  const manifestFiles = [
    '.homeycompose/app.json',
    '.homeycompose/capabilities/alarm_probe_fault.json',
    '.homeycompose/flow/conditions/temperature_higher.json',
    '.homeycompose/flow/conditions/temperature_lower.json',
    'drivers/ktype_probe/driver.compose.json',
  ];

  for (const relPath of manifestFiles) {
    const json = JSON.parse(fs.readFileSync(path.join(APP_ROOT, relPath), 'utf8'));
    const localized = collectLocalizedNodes(json, relPath);
    assert.ok(localized.length > 0, `${relPath} should contain localized strings`);
    for (const item of localized) {
      assertLocalizedEnSv(item.value, item.path);
    }
  }

  const enLocale = JSON.parse(fs.readFileSync(path.join(APP_ROOT, 'locales/en.json'), 'utf8'));
  const svLocale = JSON.parse(fs.readFileSync(path.join(APP_ROOT, 'locales/sv.json'), 'utf8'));
  assert.deepEqual(Object.keys(svLocale.settings).sort(), Object.keys(enLocale.settings).sort());
  for (const key of Object.keys(enLocale.settings)) {
    assert.ok(svLocale.settings[key].trim().length > 0, `locales/sv.json missing settings.${key}`);
  }
});
