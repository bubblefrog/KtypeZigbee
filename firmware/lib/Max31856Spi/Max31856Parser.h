#pragma once

#include <cmath>
#include <cstdint>

// MAX31856MUD+ register addresses
namespace Max31856Reg {
constexpr uint8_t CR0    = 0x00;
constexpr uint8_t CR1    = 0x01;
constexpr uint8_t MASK   = 0x02;
constexpr uint8_t CJHF   = 0x03;
constexpr uint8_t CJLF   = 0x04;
constexpr uint8_t LTHFTH = 0x05;
constexpr uint8_t LTHFTL = 0x06;
constexpr uint8_t LTLFTH = 0x07;
constexpr uint8_t LTLFTL = 0x08;
constexpr uint8_t CJTO   = 0x09;
constexpr uint8_t CJTH   = 0x0A;
constexpr uint8_t CJTL   = 0x0B;
constexpr uint8_t LTCBH  = 0x0C;
constexpr uint8_t LTCBM  = 0x0D;
constexpr uint8_t LTCBL  = 0x0E;
constexpr uint8_t SR     = 0x0F;

constexpr uint8_t WRITE_BIT = 0x80;
} // namespace Max31856Reg

// MAX31856 Fault Status Register (SR, 0x0F) bit masks
namespace Max31856FaultBit {
constexpr uint8_t OPEN     = 0x01; // Open-circuit thermocouple
constexpr uint8_t OVUV     = 0x02; // Overvoltage / undervoltage input fault
constexpr uint8_t TCLOW    = 0x04; // TC below programmed low threshold
constexpr uint8_t TCHIGH   = 0x08; // TC above programmed high threshold
constexpr uint8_t CJLOW    = 0x10; // Cold junction below low threshold
constexpr uint8_t CJHIGH   = 0x20; // Cold junction above high threshold
constexpr uint8_t TC_RANGE = 0x40; // TC outside normal operating range
constexpr uint8_t CJ_RANGE = 0x80; // Cold junction outside normal range
} // namespace Max31856FaultBit

// MAX31856 CR1[3:0] thermocouple type codes (datasheet Table 3)
enum class ThermocoupleType : uint8_t {
  B = 0x00,
  E = 0x01,
  J = 0x02,
  K = 0x03, // Default
  N = 0x04,
  R = 0x05,
  S = 0x06,
  T = 0x07,
};

// MAX31856 CR1[6:4] hardware sample averaging modes
enum class Max31856Averaging : uint8_t {
  Avg1  = 0x00,
  Avg2  = 0x01,
  Avg4  = 0x02,
  Avg8  = 0x03,
  Avg16 = 0x04,
};

struct ThermocoupleSpec {
  ThermocoupleType type;
  uint16_t zclState; // 1-based ZCL Multistate Output (0x0013) presentValue (1..8)
  char code;
  const char* name;
  float minC;
  float maxC;
};

constexpr uint16_t MAX31856_NUM_TC_TYPES = 8;

inline constexpr ThermocoupleSpec THERMOCOUPLE_SPECS[MAX31856_NUM_TC_TYPES] = {
  { ThermocoupleType::B, 1, 'B', "Type B",  250.0f, 1820.0f },
  { ThermocoupleType::E, 2, 'E', "Type E", -200.0f, 1000.0f },
  { ThermocoupleType::J, 3, 'J', "Type J", -210.0f, 1200.0f },
  { ThermocoupleType::K, 4, 'K', "Type K", -200.0f, 1372.0f },
  { ThermocoupleType::N, 5, 'N', "Type N", -200.0f, 1300.0f },
  { ThermocoupleType::R, 6, 'R', "Type R",  -50.0f, 1768.0f },
  { ThermocoupleType::S, 7, 'S', "Type S",  -50.0f, 1768.0f },
  { ThermocoupleType::T, 8, 'T', "Type T", -200.0f,  400.0f },
};

inline bool isValidThermocoupleTypeRaw(uint8_t raw) {
  return raw < MAX31856_NUM_TC_TYPES;
}

inline bool isValidZclTcState(uint16_t state) {
  return state >= 1 && state <= MAX31856_NUM_TC_TYPES;
}

inline uint16_t thermocoupleTypeToZclState(ThermocoupleType type) {
  const uint8_t idx = static_cast<uint8_t>(type);
  return (idx < MAX31856_NUM_TC_TYPES) ? static_cast<uint16_t>(idx + 1u) : 4u;
}

inline ThermocoupleType zclStateToThermocoupleType(uint16_t state,
                                                   ThermocoupleType fallback = ThermocoupleType::K) {
  if (!isValidZclTcState(state)) {
    return fallback;
  }
  return static_cast<ThermocoupleType>(state - 1u);
}

inline const ThermocoupleSpec& getThermocoupleSpec(ThermocoupleType type) {
  const uint8_t idx = static_cast<uint8_t>(type);
  return THERMOCOUPLE_SPECS[(idx < MAX31856_NUM_TC_TYPES) ? idx : 3u];
}

// Build CR0: Continuous conversion (bit 7), OCFAULT=01 (bits 5:4, for Rs<5k & C<=100nF),
// CJ enabled (bit 3=0), comparator fault mode (bit 2=0), 50/60Hz rejection (bit 0).
inline uint8_t buildMax31856Cr0(bool reject50Hz = true) {
  return static_cast<uint8_t>(0x80u | 0x10u | (reject50Hz ? 0x01u : 0x00u));
}

// Build CR1: Hardware averaging (bits 6:4) + thermocouple type (bits 3:0).
inline uint8_t buildMax31856Cr1(ThermocoupleType type,
                                Max31856Averaging avg = Max31856Averaging::Avg4) {
  return static_cast<uint8_t>(((static_cast<uint8_t>(avg) & 0x07u) << 4) |
                              (static_cast<uint8_t>(type) & 0x0Fu));
}

// Encode MAX31856 CJTO (0x09) cold-junction offset (-8.0..+7.9375 C, signed 8-bit 0.0625 C/LSB).
inline uint8_t encodeMax31856Cjto(float offsetC) {
  if (std::isnan(offsetC)) {
    return 0x00u;
  }
  if (offsetC < -8.0f) {
    offsetC = -8.0f;
  } else if (offsetC > 7.9375f) {
    offsetC = 7.9375f;
  }
  int32_t lsb = static_cast<int32_t>(std::lround(offsetC * 16.0f));
  if (lsb < -128) lsb = -128;
  if (lsb > 127) lsb = 127;
  return static_cast<uint8_t>(static_cast<int8_t>(lsb));
}

enum class Max31856Status : uint8_t {
  Ok = 0,
  OpenThermocouple = 1,
  OverUnderVoltage = 2,
  OutOfRange = 3,
  SpiError = 4,
};

inline const char* max31856StatusName(Max31856Status status) {
  switch (status) {
    case Max31856Status::Ok:               return "OK";
    case Max31856Status::OpenThermocouple: return "OPEN_TC";
    case Max31856Status::OverUnderVoltage: return "OV_UV";
    case Max31856Status::OutOfRange:       return "OUT_OF_RANGE";
    case Max31856Status::SpiError:         return "SPI_ERR";
    default:                               return "UNKNOWN";
  }
}

struct Max31856Reading {
  Max31856Status status;
  float celsius;       // Linearized thermocouple temperature (C), NAN on fault
  float coldJunctionC; // Internal cold-junction temperature (C), NAN on SPI error
  uint8_t faultReg;    // Raw SR (0x0F) byte

  bool isOk() const { return status == Max31856Status::Ok; }
};

// Decode 19-bit signed linearized thermocouple temperature (LTCBH, LTCBM, LTCBL) -> 0.0078125 C/LSB
inline float decodeMax31856TcBytes(uint8_t ltcbh, uint8_t ltcbm, uint8_t ltcbl) {
  uint32_t raw24 = (static_cast<uint32_t>(ltcbh) << 16) |
                   (static_cast<uint32_t>(ltcbm) << 8) |
                   static_cast<uint32_t>(ltcbl);
  if (raw24 & 0x00800000u) {
    raw24 |= 0xFF000000u; // Sign-extend 24-bit two's complement to 32-bit
  }
  const int32_t raw19 = static_cast<int32_t>(raw24) >> 5;
  return static_cast<float>(raw19) * 0.0078125f;
}

// Decode 14-bit signed cold-junction temperature (CJTH, CJTL) -> 0.015625 C/LSB
inline float decodeMax31856CjBytes(uint8_t cjth, uint8_t cjtl) {
  const int16_t raw16 = static_cast<int16_t>((static_cast<uint16_t>(cjth) << 8) |
                                             static_cast<uint16_t>(cjtl));
  const int16_t raw14 = raw16 >> 2;
  return static_cast<float>(raw14) * 0.015625f;
}

// Decode a 6-byte burst read starting at register 0x0A: [CJTH, CJTL, LTCBH, LTCBM, LTCBL, SR]
inline Max31856Reading decodeMax31856Burst(const uint8_t buf[6]) {
  bool allZero = true;
  bool allFF = true;
  for (int i = 0; i < 6; ++i) {
    if (buf[i] != 0x00u) allZero = false;
    if (buf[i] != 0xFFu) allFF = false;
  }
  if (allZero || allFF) {
    return { Max31856Status::SpiError, NAN, NAN, buf[5] };
  }

  const float cjC = decodeMax31856CjBytes(buf[0], buf[1]);
  const float tcC = decodeMax31856TcBytes(buf[2], buf[3], buf[4]);
  const uint8_t sr = buf[5];

  if (sr & Max31856FaultBit::OPEN) {
    return { Max31856Status::OpenThermocouple, NAN, cjC, sr };
  }
  if (sr & Max31856FaultBit::OVUV) {
    return { Max31856Status::OverUnderVoltage, NAN, cjC, sr };
  }
  if (sr & (Max31856FaultBit::TC_RANGE | Max31856FaultBit::CJ_RANGE)) {
    return { Max31856Status::OutOfRange, NAN, cjC, sr };
  }

  return { Max31856Status::Ok, tcC, cjC, sr };
}

// Lightweight 3-sample median filter to reject transient EMI spikes on long probe leads.
class MedianFilter3 {
public:
  void reset() { count_ = 0; index_ = 0; }

  float update(float sample) {
    buf_[index_] = sample;
    index_ = (index_ + 1) % 3;
    if (count_ < 3) {
      count_++;
    }
    if (count_ == 1) {
      return buf_[0];
    }
    if (count_ == 2) {
      return 0.5f * (buf_[0] + buf_[1]);
    }
    float a = buf_[0];
    float b = buf_[1];
    float c = buf_[2];
    if (a > b) { float t = a; a = b; b = t; }
    if (b > c) { float t = b; b = c; c = t; }
    if (a > b) { float t = a; a = b; b = t; }
    return b;
  }

private:
  float buf_[3] = {0.0f, 0.0f, 0.0f};
  uint8_t count_ = 0;
  uint8_t index_ = 0;
};
