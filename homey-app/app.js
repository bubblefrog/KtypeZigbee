'use strict';

const Homey = require('homey');

class AfPrototypingZigbeeApp extends Homey.App {

  async onInit() {
    this.log('AF Prototyping Zigbee app initialized');
  }

}

module.exports = AfPrototypingZigbeeApp;
