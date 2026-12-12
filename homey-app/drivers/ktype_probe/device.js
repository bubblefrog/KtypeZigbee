'use strict';

const { ZigBeeDevice } = require('homey-zigbeedriver');
const { parseTemperatureC, validateReportingSettings } = require('../../lib/temperatureLogic');

const TEMP_ENDPOINT = 1;
const FAULT_ENDPOINT = 2;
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

    // Configure attribute reporting on first initialization (or after re-pair)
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
    }

    // Read initial values on startup
    await this._readInitialState(tempEp, faultEp);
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

  async _readInitialState(tempEp, faultEp) {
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

  async onSettings({ newSettings, changedKeys }) {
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
