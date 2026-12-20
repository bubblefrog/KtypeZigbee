'use strict';

const { ZigBeeDevice } = require('homey-zigbeedriver');
const {
  DEFAULT_THERMOCOUPLE_TYPE,
  thermocoupleTypeToZclState,
  zclStateToThermocoupleType,
  parseTemperatureC,
  validateReportingSettings,
} = require('../../lib/temperatureLogic');

const TEMP_ENDPOINT = 1;
const FAULT_ENDPOINT = 2;
const TC_TYPE_ENDPOINT = 3;
const REPORTING_SETTING_KEYS = [
  'report_min_interval',
  'report_max_interval',
  'report_delta_temp',
];

class KTypeProbeDevice extends ZigBeeDevice {

  async onNodeInit({ zclNode }) {
    this.enableDebug();
    this.printNode();
    this.log('KTypeProbeDevice initializing...', this.getData());

    this._lastRawTempC = null;

    const tempEp = zclNode.endpoints[TEMP_ENDPOINT];
    const faultEp = zclNode.endpoints[FAULT_ENDPOINT];
    const tcTypeEp = zclNode.endpoints[TC_TYPE_ENDPOINT];

    if (tempEp && tempEp.clusters && tempEp.clusters.analogInput) {
      tempEp.clusters.analogInput.on('attr.presentValue', value => {
        this._handleTemperatureReport(value);
      });
    } else {
      this.error('Endpoint 1 analogInput cluster not found on node');
    }

    if (faultEp && faultEp.clusters && faultEp.clusters.binaryInput) {
      faultEp.clusters.binaryInput.on('attr.presentValue', value => {
        this._handleFaultReport(value);
      });
    } else {
      this.error('Endpoint 2 binaryInput cluster not found on node');
    }

    if (tcTypeEp && tcTypeEp.clusters && tcTypeEp.clusters.multistateOutput) {
      tcTypeEp.clusters.multistateOutput.on('attr.presentValue', value => {
        this._handleThermocoupleTypeReport(value);
      });
    } else {
      this.log('Endpoint 3 multistateOutput cluster not present (legacy MAX6675 firmware)');
    }

    // Configure attribute reporting & initial thermocouple type on first initialization (or re-pair)
    if (this.isFirstInit()) {
      await this._applyTemperatureReporting(this.getSettings()).catch(err => {
        this.error('Initial AnalogInput configureReporting failed:', err);
      });

      // Boolean (discrete) attributes must not pass minChange per ZCL spec
      if (faultEp && faultEp.clusters && faultEp.clusters.binaryInput) {
        try {
          await faultEp.clusters.binaryInput.configureReporting({
            presentValue: {
              minInterval: 1,
              maxInterval: 300,
            },
          });
        } catch (err) {
          this.log('BinaryInput configureReporting skipped:', err.message);
        }
      }

      if (tcTypeEp && tcTypeEp.clusters && tcTypeEp.clusters.multistateOutput) {
        const configuredType = this.getSetting('thermocouple_type') || DEFAULT_THERMOCOUPLE_TYPE;
        await this._applyThermocoupleType(configuredType).catch(err => {
          this.log('Initial thermocouple type sync skipped:', err.message);
        });
      }
    }

    // Read initial values on startup
    await this._readInitialState(tempEp, faultEp, tcTypeEp);
  }

  async _applyTemperatureReporting(settings) {
    const validated = validateReportingSettings(settings);
    if (!validated.valid) {
      throw new Error(this.homey.__('settings.invalid_interval'));
    }

    const tempEp = this.zclNode?.endpoints?.[TEMP_ENDPOINT];
    if (!tempEp || !tempEp.clusters || !tempEp.clusters.analogInput) {
      throw new Error(this.homey.__('settings.apply_failed'));
    }

    this.log(
      `Applying AnalogInput reporting: min=${validated.minInterval}s, max=${validated.maxInterval}s, delta=${validated.deltaTemp} C`,
    );

    try {
      await tempEp.clusters.analogInput.configureReporting({
        presentValue: {
          minInterval: validated.minInterval,
          maxInterval: validated.maxInterval,
          minChange: validated.deltaTemp,
        },
      });
    } catch (err) {
      this.error('Failed to send AnalogInput configureReporting:', err);
      throw new Error(this.homey.__('settings.apply_failed'));
    }
  }

  async _applyThermocoupleType(tcType) {
    const zclState = thermocoupleTypeToZclState(tcType);
    if (zclState === null) {
      throw new Error(this.homey.__('settings.tc_type_invalid'));
    }

    const tcTypeEp = this.zclNode?.endpoints?.[TC_TYPE_ENDPOINT];
    if (!tcTypeEp || !tcTypeEp.clusters || !tcTypeEp.clusters.multistateOutput) {
      throw new Error(this.homey.__('settings.tc_type_unsupported'));
    }

    this.log(`Writing thermocouple type to EP3: Type ${tcType} (ZCL state=${zclState})`);

    try {
      await tcTypeEp.clusters.multistateOutput.writeAttributes({
        presentValue: zclState,
      });
    } catch (err) {
      this.error('Failed to write MultistateOutput thermocouple type:', err);
      throw new Error(this.homey.__('settings.tc_type_apply_failed'));
    }
  }

  async _readInitialState(tempEp, faultEp, tcTypeEp) {
    if (tcTypeEp && tcTypeEp.clusters && tcTypeEp.clusters.multistateOutput) {
      try {
        const res = await tcTypeEp.clusters.multistateOutput.readAttributes(['presentValue']);
        if (typeof res.presentValue === 'number') {
          this._handleThermocoupleTypeReport(res.presentValue);
        }
      } catch (err) {
        this.log('Initial thermocouple type read skipped:', err.message);
      }
    }

    if (faultEp && faultEp.clusters && faultEp.clusters.binaryInput) {
      try {
        const res = await faultEp.clusters.binaryInput.readAttributes(['presentValue']);
        if (typeof res.presentValue === 'boolean') {
          this._handleFaultReport(res.presentValue);
        }
      } catch (err) {
        this.log('Initial fault read skipped:', err.message);
      }
    }

    if (tempEp && tempEp.clusters && tempEp.clusters.analogInput) {
      try {
        const res = await tempEp.clusters.analogInput.readAttributes(['presentValue']);
        if (typeof res.presentValue === 'number') {
          this._handleTemperatureReport(res.presentValue);
        }
      } catch (err) {
        this.log('Initial temperature read skipped:', err.message);
      }
    }
  }

  _handleTemperatureReport(rawCelsius) {
    const offsetC = this.getSetting('temp_offset') || 0;
    const tempC = parseTemperatureC(rawCelsius, offsetC);
    if (tempC === null) {
      this.log('Ignoring non-finite temperature report:', rawCelsius);
      return;
    }

    this._lastRawTempC = rawCelsius;
    this.log(`Temperature report: raw=${rawCelsius.toFixed(2)} C, adjusted=${tempC.toFixed(2)} C`);
    this.setCapabilityValue('measure_temperature', tempC).catch(this.error);
  }

  _handleFaultReport(isFault) {
    const fault = Boolean(isFault);
    this.log(`Probe fault report: ${fault}`);
    this.setCapabilityValue('alarm_probe_fault', fault).catch(this.error);
  }

  _handleThermocoupleTypeReport(zclState) {
    const tcType = zclStateToThermocoupleType(zclState);
    if (!tcType) {
      this.log('Ignoring unrecognized thermocouple ZCL state:', zclState);
      return;
    }
    this.log(`Thermocouple type reported by probe: Type ${tcType} (ZCL state=${zclState})`);
    if (this.getSetting('thermocouple_type') !== tcType) {
      this.setSettings({ thermocouple_type: tcType }).catch(err => {
        this.error('Failed to sync thermocouple_type setting:', err);
      });
    }
  }

  async onSettings({ newSettings, changedKeys }) {
    if (changedKeys.includes('thermocouple_type')) {
      await this._applyThermocoupleType(newSettings.thermocouple_type);
    }

    const reportingChanged = changedKeys.some(key => REPORTING_SETTING_KEYS.includes(key));
    if (reportingChanged) {
      await this._applyTemperatureReporting(newSettings);
    }

    if (changedKeys.includes('temp_offset') && this._lastRawTempC !== null) {
      const updatedTemp = parseTemperatureC(this._lastRawTempC, newSettings.temp_offset);
      if (updatedTemp !== null) {
        await this.setCapabilityValue('measure_temperature', updatedTemp).catch(this.error);
      }
    }
  }

}

module.exports = KTypeProbeDevice;
