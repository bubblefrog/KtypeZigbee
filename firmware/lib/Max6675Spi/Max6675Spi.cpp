#include "Max6675Spi.h"

#ifdef ARDUINO

Max6675Spi::Max6675Spi(int sckPin, int misoPin, int csPin, SPIClass& spi)
    : sckPin_(sckPin), misoPin_(misoPin), csPin_(csPin), spi_(spi) {}

void Max6675Spi::begin() {
  pinMode(csPin_, OUTPUT);
  digitalWrite(csPin_, HIGH);
  // MAX6675 is read-only (no MOSI required)
  spi_.begin(sckPin_, misoPin_, -1, csPin_);
  lastReadMs_ = millis();
}

Max6675Reading Max6675Spi::read() {
  const uint32_t now = millis();
  if (hasRead_ && (now - lastReadMs_) < MIN_CONVERSION_MS) {
    return lastReading_;
  }

  spi_.beginTransaction(SPISettings(SPI_CLOCK_HZ, MSBFIRST, SPI_MODE0));
  digitalWrite(csPin_, LOW);
  delayMicroseconds(1); // t_CSS >= 100 ns per datasheet
  const uint16_t raw = spi_.transfer16(0x0000);
  digitalWrite(csPin_, HIGH);
  spi_.endTransaction();

  lastReadMs_ = now;
  hasRead_ = true;
  lastReading_ = decodeMax6675Raw(raw);
  return lastReading_;
}

#endif // ARDUINO
