#pragma once

#include "Max6675Parser.h"

#ifdef ARDUINO
#include <Arduino.h>
#include <SPI.h>

class Max6675Spi {
 public:
  Max6675Spi(int sckPin, int misoPin, int csPin, SPIClass& spi = SPI);

  void begin();
  Max6675Reading read();

 private:
  static constexpr uint32_t SPI_CLOCK_HZ = 2000000; // MAX6675 max is 4.3 MHz
  static constexpr uint32_t MIN_CONVERSION_MS = 250; // Datasheet max is 220 ms

  int sckPin_;
  int misoPin_;
  int csPin_;
  SPIClass& spi_;
  uint32_t lastReadMs_ = 0;
  Max6675Reading lastReading_{};
  bool hasRead_ = false;
};

#endif // ARDUINO
