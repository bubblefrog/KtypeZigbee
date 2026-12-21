'use strict';

const Homey = require('homey');
const { isTemperatureHigher, isTemperatureLower } = require('../../lib/temperatureLogic');

class AfpTc1Driver extends Homey.Driver {

  async onInit() {
    this.log('AFP-TC1 driver initialized');

    this.homey.flow.getConditionCard('temperature_higher')
      .registerRunListener(async args => {
        const currentTemp = args.device.getCapabilityValue('measure_temperature');
        const probeFault = Boolean(args.device.getCapabilityValue('alarm_probe_fault'));
        return isTemperatureHigher(currentTemp, args.temperature, probeFault);
      });

    this.homey.flow.getConditionCard('temperature_lower')
      .registerRunListener(async args => {
        const currentTemp = args.device.getCapabilityValue('measure_temperature');
        const probeFault = Boolean(args.device.getCapabilityValue('alarm_probe_fault'));
        return isTemperatureLower(currentTemp, args.temperature, probeFault);
      });
  }

}

module.exports = AfpTc1Driver;
