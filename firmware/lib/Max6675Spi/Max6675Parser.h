#pragma once

#include <cmath>
#include <cstdint>

enum class Max6675Status : uint8_t {
  Ok = 0,
  OpenThermocouple = 1,
  SpiError = 2,
};

struct Max6675Reading {
  Max6675Status status = Max6675Status::SpiError;
  float celsius = NAN;
  uint16_t raw = 0;

  bool isOk() const { return status == Max6675Status::Ok; }
};

// Pure MAX6675 16-bit SPI frame decoder (datasheet format):
//   Bit 15:    Dummy sign bit (always 0)
//   Bits 14:3: 12-bit unsigned temperature in 0.25 C steps (0.00 .. 1023.75 C)
//   Bit 2:     Thermocouple input (1 = open circuit / disconnected)
//   Bit 1:     Device ID (always 0 on MAX6675)
//   Bit 0:     Three-state
inline Max6675Reading decodeMax6675Raw(uint16_t raw) {
  Max6675Reading result;
  result.raw = raw;

  // All-zero or all-one indicates disconnected/unpowered SPI bus
  if (raw == 0x0000 || raw == 0xFFFF) {
    result.status = Max6675Status::SpiError;
    result.celsius = NAN;
    return result;
  }

  // Validate fixed datasheet bits: bit 15 (sign=0) and bit 1 (device ID=0)
  if ((raw & 0x8002u) != 0u) {
    result.status = Max6675Status::SpiError;
    result.celsius = NAN;
    return result;
  }

  // Bit 2 = 1 means thermocouple open circuit
  if ((raw & 0x0004u) != 0u) {
    result.status = Max6675Status::OpenThermocouple;
    result.celsius = NAN;
    return result;
  }

  const uint16_t counts = static_cast<uint16_t>((raw >> 3) & 0x0FFFu);
  result.status = Max6675Status::Ok;
  result.celsius = static_cast<float>(counts) * 0.25f;
  return result;
}

// 3-sample median filter to reject single-sample EMI spikes on thermocouple leads.
class MedianFilter3 {
 public:
  void reset() {
    count_ = 0;
    index_ = 0;
  }

  float update(float sample) {
    buf_[index_] = sample;
    index_ = static_cast<uint8_t>((index_ + 1) % 3);
    if (count_ < 3) {
      count_++;
    }

    if (count_ == 1) {
      return buf_[0];
    }
    if (count_ == 2) {
      return (buf_[0] + buf_[1]) * 0.5f;
    }

    float a = buf_[0];
    float b = buf_[1];
    float c = buf_[2];
    if (a > b) {
      float t = a; a = b; b = t;
    }
    if (b > c) {
      float t = b; b = c; c = t;
    }
    if (a > b) {
      float t = a; a = b; b = t;
    }
    return b;
  }

 private:
  float buf_[3] = {0.0f, 0.0f, 0.0f};
  uint8_t count_ = 0;
  uint8_t index_ = 0;
};
