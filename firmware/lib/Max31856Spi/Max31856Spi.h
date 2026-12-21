#pragma once

#include <stdint.h>
#include "Max31856Parser.h"

class Max31856Spi {
public:
  Max31856Spi(int sckPin, int misoPin, int mosiPin, int csPin,
              int drdyPin = -1, int faultPin = -1, uint32_t clockHz = 1000000);

  // Initialize SPI bus and configure MAX31856. Returns true if CR0/CR1/CJTO readback matches.
  bool begin(ThermocoupleType type = ThermocoupleType::K,
             Max31856Averaging avg = Max31856Averaging::Avg4,
             bool reject50Hz = true,
             float cjOffsetC = 0.0f);

  // Reconfigure thermocouple type at runtime. Returns true if register readback matches.
  bool setThermocoupleType(ThermocoupleType type);

  // Update hardware cold-junction offset register (CJTO, -8.0..+7.9375 C).
  bool setColdJunctionOffset(float cjOffsetC);

  ThermocoupleType getThermocoupleType() const { return tcType_; }

  // Read CJ + linearized TC + fault status in a single 6-byte SPI burst.
  Max31856Reading read();

  // Read all 16 MAX31856 registers (0x00..0x0F) for bring-up diagnostics.
  void readAllRegisters(uint8_t regs[16]);

  // Optional hardware pin status helpers (active-low on MAX31856)
  bool isDataReady() const;
  bool isFaultPinAsserted() const;

private:
  void writeRegister(uint8_t reg, uint8_t value);
  uint8_t readRegister(uint8_t reg);
  void readRegisters(uint8_t startReg, uint8_t* dest, uint8_t len);
  bool applyConfig();

  int sckPin_;
  int misoPin_;
  int mosiPin_;
  int csPin_;
  int drdyPin_;
  int faultPin_;
  uint32_t clockHz_;

  ThermocoupleType tcType_ = ThermocoupleType::K;
  Max31856Averaging avg_ = Max31856Averaging::Avg4;
  bool reject50Hz_ = true;
  float cjOffsetC_ = 0.0f;
};
