'use strict';

const Homey = require('homey');

class KTypeZigbeeApp extends Homey.App {

  async onInit() {
    this.log('K-Type Zigbee Probe app initialized');
  }

}

module.exports = KTypeZigbeeApp;
