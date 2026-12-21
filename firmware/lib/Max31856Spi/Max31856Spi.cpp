#include "Max31856Spi.h"

#ifdef ARDUINO
#include <Arduino.h>
#include <SPI.h>

Max31856Spi::Max31856Spi(int sckPin, int misoPin, int mosiPin, int csPin,
                         int drdyPin, int faultPin, uint32_t clockHz)
    : sckPin_(sckPin),
      misoPin_(misoPin),
      mosiPin_(mosiPin),
      csPin_(csPin),
      drdyPin_(drdyPin),
      faultPin_(faultPin),
      clockHz_(clockHz) {}

bool Max31856Spi::begin(ThermocoupleType type, Max31856Averaging avg, bool reject50Hz, float cjOffsetC) {
  tcType_ = type;
  avg_ = avg;
  reject50Hz_ = reject50Hz;
  cjOffsetC_ = cjOffsetC;

  pinMode(csPin_, OUTPUT);
  digitalWrite(csPin_, HIGH);
  if (drdyPin_ >= 0) {
    pinMode(drdyPin_, INPUT);
  }
  if (faultPin_ >= 0) {
    pinMode(faultPin_, INPUT);
  }

  SPI.begin(sckPin_, misoPin_, mosiPin_, -1);
  delay(10);
  return applyConfig();
}

bool Max31856Spi::setThermocoupleType(ThermocoupleType type) {
  tcType_ = type;
  return applyConfig();
}

bool Max31856Spi::setColdJunctionOffset(float cjOffsetC) {
  cjOffsetC_ = cjOffsetC;
  return applyConfig();
}

bool Max31856Spi::applyConfig() {
  const uint8_t cr0 = buildMax31856Cr0(reject50Hz_);
  const uint8_t cr1 = buildMax31856Cr1(tcType_, avg_);
  const uint8_t cjto = encodeMax31856Cjto(cjOffsetC_);

  writeRegister(Max31856Reg::MASK, 0x00u); // Unmask all faults in SR / FAULT pin
  writeRegister(Max31856Reg::CJTO, cjto);
  writeRegister(Max31856Reg::CR1, cr1);
  writeRegister(Max31856Reg::CR0, cr0);

  const uint8_t readCr0 = readRegister(Max31856Reg::CR0);
  const uint8_t readCr1 = readRegister(Max31856Reg::CR1);
  const uint8_t readCjto = readRegister(Max31856Reg::CJTO);
  return (readCr0 == cr0) && (readCr1 == cr1) && (readCjto == cjto);
}

Max31856Reading Max31856Spi::read() {
  uint8_t buf[6] = {0};
  readRegisters(Max31856Reg::CJTH, buf, sizeof(buf));
  return decodeMax31856Burst(buf);
}

void Max31856Spi::readAllRegisters(uint8_t regs[16]) {
  readRegisters(Max31856Reg::CR0, regs, 16);
}

bool Max31856Spi::isDataReady() const {
  if (drdyPin_ < 0) {
    return true;
  }
  return digitalRead(drdyPin_) == LOW;
}

bool Max31856Spi::isFaultPinAsserted() const {
  if (faultPin_ < 0) {
    return false;
  }
  return digitalRead(faultPin_) == LOW;
}

void Max31856Spi::writeRegister(uint8_t reg, uint8_t value) {
  SPI.beginTransaction(SPISettings(clockHz_, MSBFIRST, SPI_MODE1));
  digitalWrite(csPin_, LOW);
  SPI.transfer(static_cast<uint8_t>(reg | Max31856Reg::WRITE_BIT));
  SPI.transfer(value);
  digitalWrite(csPin_, HIGH);
  SPI.endTransaction();
}

uint8_t Max31856Spi::readRegister(uint8_t reg) {
  uint8_t val = 0;
  readRegisters(reg, &val, 1);
  return val;
}

void Max31856Spi::readRegisters(uint8_t startReg, uint8_t* dest, uint8_t len) {
  SPI.beginTransaction(SPISettings(clockHz_, MSBFIRST, SPI_MODE1));
  digitalWrite(csPin_, LOW);
  SPI.transfer(static_cast<uint8_t>(startReg & 0x7Fu));
  for (uint8_t i = 0; i < len; ++i) {
    dest[i] = SPI.transfer(0x00u);
  }
  digitalWrite(csPin_, HIGH);
  SPI.endTransaction();
}
#endif
