'use strict';

const fs = require('node:fs');
const path = require('node:path');
const test = require('node:test');
const assert = require('node:assert/strict');
const { CLUSTER, Cluster, ZCLDataTypes } = require('zigbee-clusters');
const {
  THERMOCOUPLE_TYPES,
  DEFAULT_THERMOCOUPLE_TYPE,
  thermocoupleTypeToZclState,
  zclStateToThermocoupleType,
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

test('zigbee-clusters provides built-in MULTI_STATE_OUTPUT (0x0013) uint16 presentValue', () => {
  assert.equal(CLUSTER.MULTI_STATE_OUTPUT.ID, 19);
  assert.equal(CLUSTER.MULTI_STATE_OUTPUT.NAME, 'multistateOutput');
  const cls = Cluster.getCluster('multistateOutput');
  assert.ok(cls);
  assert.equal(cls.ATTRIBUTES.presentValue.id, 0x0055);
  assert.equal(cls.ATTRIBUTES.presentValue.type, ZCLDataTypes.uint16);
});

test('thermocouple type mapping defaults to K (ZCL state 4) and roundtrips all 8 MAX31856 types', () => {
  assert.equal(DEFAULT_THERMOCOUPLE_TYPE, 'K');
  assert.equal(thermocoupleTypeToZclState('K'), 4);
  assert.equal(thermocoupleTypeToZclState('k'), 4);
  assert.equal(zclStateToThermocoupleType(4), 'K');

  const expected = [
    ['B', 1], ['E', 2], ['J', 3], ['K', 4],
    ['N', 5], ['R', 6], ['S', 7], ['T', 8],
  ];
  assert.equal(Object.keys(THERMOCOUPLE_TYPES).length, 8);
  for (const [code, state] of expected) {
    assert.equal(thermocoupleTypeToZclState(code), state);
    assert.equal(zclStateToThermocoupleType(state), code);
  }

  assert.equal(thermocoupleTypeToZclState('Z'), null);
  assert.equal(thermocoupleTypeToZclState(null), null);
  assert.equal(zclStateToThermocoupleType(0), null);
  assert.equal(zclStateToThermocoupleType(9), null);
  assert.equal(zclStateToThermocoupleType(4.5), null);
});

test('driver.compose.json defines AF Prototyping AFP-TC1 identity, EP3, and all 8 thermocouple types', () => {
  const app = JSON.parse(
    fs.readFileSync(path.join(APP_ROOT, '.homeycompose/app.json'), 'utf8'),
  );
  assert.equal(app.id, 'com.afprototyping.zigbee');
  assert.equal(app.author.name, 'AF Prototyping');

  const driver = JSON.parse(
    fs.readFileSync(path.join(APP_ROOT, 'drivers/afp_tc1/driver.compose.json'), 'utf8'),
  );
  assert.deepEqual(driver.zigbee.manufacturerName, ['afprototyping']);
  assert.deepEqual(driver.zigbee.productId, ['AFP-TC1']);
  assert.deepEqual(driver.zigbee.endpoints['3'].clusters, [0, 3, 19]);

  const tcGroup = driver.settings.find(g => g.children?.some(c => c.id === 'thermocouple_type'));
  assert.ok(tcGroup, 'thermocouple_type setting must exist');
  const tcSetting = tcGroup.children.find(c => c.id === 'thermocouple_type');
  assert.equal(tcSetting.value, 'K');
  const ids = tcSetting.values.map(v => v.id).sort();
  assert.deepEqual(ids, ['B', 'E', 'J', 'K', 'N', 'R', 'S', 'T']);
});

test('parseTemperatureC handles full MAX31856 range (-210 to 1820 C), offsets, and 0.01 C precision', () => {
  assert.equal(parseTemperatureC(-195.75), -195.75);
  assert.equal(parseTemperatureC(25.234), 25.23);
  assert.equal(parseTemperatureC(327.75), 327.75); // Above ZCL 0x0402 limit
  assert.equal(parseTemperatureC(850.5, -1.25), 849.25);
  assert.equal(parseTemperatureC(1372.0), 1372.0);
  assert.equal(parseTemperatureC(1819.992), 1819.99);
  assert.equal(parseTemperatureC(NaN), null);
  assert.equal(parseTemperatureC(Infinity), null);
  assert.equal(parseTemperatureC('100'), null);
});

test('validateReportingSettings validates intervals, 0.1 C delta precision, and min <= max', () => {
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
      report_delta_temp: 0.1,
    }),
    {
      valid: true,
      minInterval: 10,
      maxInterval: 30,
      deltaTemp: 0.1,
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
      report_delta_temp: 0.05,
    }).valid,
    false,
  );
});

test('isTemperatureHigher evaluates float comparisons accurately and guards probe faults', () => {
  assert.equal(isTemperatureHigher(450.25, 450.0, false), true);
  assert.equal(isTemperatureHigher(450.0, 450.0, false), false);
  assert.equal(isTemperatureHigher(449.75, 450.0, false), false);
  assert.equal(isTemperatureHigher(-10.5, -20.0, false), true);
  assert.equal(isTemperatureHigher(500.0, 100.0, true), false);
  assert.equal(isTemperatureHigher(null, 100.0, false), false);
});

test('isTemperatureLower evaluates float comparisons accurately and guards probe faults', () => {
  assert.equal(isTemperatureLower(99.75, 100.0, false), true);
  assert.equal(isTemperatureLower(100.0, 100.0, false), false);
  assert.equal(isTemperatureLower(100.25, 100.0, false), false);
  assert.equal(isTemperatureLower(-25.0, -20.0, false), true);
  assert.equal(isTemperatureLower(20.0, 100.0, true), false);
  assert.equal(isTemperatureLower(null, 100.0, false), false);
});

test('every Homey manifest string and locale key includes Swedish (sv) translation', () => {
  const manifestFiles = [
    '.homeycompose/app.json',
    '.homeycompose/capabilities/alarm_probe_fault.json',
    '.homeycompose/flow/conditions/temperature_higher.json',
    '.homeycompose/flow/conditions/temperature_lower.json',
    'drivers/afp_tc1/driver.compose.json',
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
