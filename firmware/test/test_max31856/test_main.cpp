#include <unity.h>
#include <cmath>
#include "Max31856Parser.h"

static void encodeTcBytes(float celsius, uint8_t out[3]) {
  const int32_t raw19 = static_cast<int32_t>(std::lround(celsius / 0.0078125f));
  const uint32_t raw24 = static_cast<uint32_t>(raw19 << 5) & 0x00FFFFFFu;
  out[0] = static_cast<uint8_t>((raw24 >> 16) & 0xFFu);
  out[1] = static_cast<uint8_t>((raw24 >> 8) & 0xFFu);
  out[2] = static_cast<uint8_t>(raw24 & 0xFFu);
}

static void encodeCjBytes(float celsius, uint8_t out[2]) {
  const int16_t raw14 = static_cast<int16_t>(std::lround(celsius / 0.015625f));
  const uint16_t raw16 = static_cast<uint16_t>(raw14 << 2);
  out[0] = static_cast<uint8_t>((raw16 >> 8) & 0xFFu);
  out[1] = static_cast<uint8_t>(raw16 & 0xFFu);
}

void test_decode_tc_datasheet_vectors() {
  // Datasheet Table 5 exact binary vectors
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1600.0f, decodeMax31856TcBytes(0x64, 0x00, 0x00));
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1000.0f, decodeMax31856TcBytes(0x3E, 0x80, 0x00));
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 100.9375f, decodeMax31856TcBytes(0x06, 0x4F, 0x00));
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0078125f, decodeMax31856TcBytes(0x00, 0x00, 0x20));
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, decodeMax31856TcBytes(0x00, 0x00, 0x00));
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, -0.0078125f, decodeMax31856TcBytes(0xFF, 0xFF, 0xE0));
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, -0.0625f, decodeMax31856TcBytes(0xFF, 0xFF, 0x00));
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, -250.0f, decodeMax31856TcBytes(0xF0, 0x60, 0x00));
}

void test_decode_cj_positive_and_negative() {
  uint8_t cj[2];
  encodeCjBytes(25.25f, cj);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 25.25f, decodeMax31856CjBytes(cj[0], cj[1]));

  encodeCjBytes(-12.5f, cj);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, -12.5f, decodeMax31856CjBytes(cj[0], cj[1]));
}

void test_decode_burst_ok_full_range() {
  uint8_t buf[6];
  encodeCjBytes(24.5f, &buf[0]);
  encodeTcBytes(1372.0f, &buf[2]); // Type K max
  buf[5] = 0x00;

  const auto r1 = decodeMax31856Burst(buf);
  TEST_ASSERT_EQUAL(Max31856Status::Ok, r1.status);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1372.0f, r1.celsius);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 24.5f, r1.coldJunctionC);

  encodeTcBytes(-195.75f, &buf[2]); // Cryogenic negative temp
  const auto r2 = decodeMax31856Burst(buf);
  TEST_ASSERT_EQUAL(Max31856Status::Ok, r2.status);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -195.75f, r2.celsius);
}

void test_decode_burst_faults_and_spi_errors() {
  uint8_t buf[6];
  encodeCjBytes(25.0f, &buf[0]);
  encodeTcBytes(100.0f, &buf[2]);

  buf[5] = Max31856FaultBit::OPEN;
  auto r = decodeMax31856Burst(buf);
  TEST_ASSERT_EQUAL(Max31856Status::OpenThermocouple, r.status);
  TEST_ASSERT_TRUE(std::isnan(r.celsius));

  buf[5] = Max31856FaultBit::OVUV;
  r = decodeMax31856Burst(buf);
  TEST_ASSERT_EQUAL(Max31856Status::OverUnderVoltage, r.status);
  TEST_ASSERT_TRUE(std::isnan(r.celsius));

  buf[5] = Max31856FaultBit::TC_RANGE;
  r = decodeMax31856Burst(buf);
  TEST_ASSERT_EQUAL(Max31856Status::OutOfRange, r.status);

  buf[5] = Max31856FaultBit::CJ_RANGE;
  r = decodeMax31856Burst(buf);
  TEST_ASSERT_EQUAL(Max31856Status::OutOfRange, r.status);

  const uint8_t allZero[6] = {0, 0, 0, 0, 0, 0};
  const uint8_t allFF[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  TEST_ASSERT_EQUAL(Max31856Status::SpiError, decodeMax31856Burst(allZero).status);
  TEST_ASSERT_EQUAL(Max31856Status::SpiError, decodeMax31856Burst(allFF).status);
}

void test_register_builders_and_tc_type_mapping() {
  // CR0: CMODE=1 (0x80) | OCFAULT=01 (0x10) | 50Hz (0x01) = 0x91
  TEST_ASSERT_EQUAL_HEX8(0x91, buildMax31856Cr0(true));
  TEST_ASSERT_EQUAL_HEX8(0x90, buildMax31856Cr0(false));

  // CR1: Avg4 (0x20) | Type K (0x03) = 0x23
  TEST_ASSERT_EQUAL_HEX8(0x23, buildMax31856Cr1(ThermocoupleType::K, Max31856Averaging::Avg4));
  TEST_ASSERT_EQUAL_HEX8(0x27, buildMax31856Cr1(ThermocoupleType::T, Max31856Averaging::Avg4));
  TEST_ASSERT_EQUAL_HEX8(0x00, buildMax31856Cr1(ThermocoupleType::B, Max31856Averaging::Avg1));

  // CJTO: signed 8-bit 0.0625 C/LSB (-8.0..+7.9375 C)
  TEST_ASSERT_EQUAL_HEX8(0x00, encodeMax31856Cjto(0.0f));
  TEST_ASSERT_EQUAL_HEX8(0x84, encodeMax31856Cjto(-7.75f));
  TEST_ASSERT_EQUAL_HEX8(0x80, encodeMax31856Cjto(-8.0f));
  TEST_ASSERT_EQUAL_HEX8(0x80, encodeMax31856Cjto(-12.0f)); // clamped
  TEST_ASSERT_EQUAL_HEX8(0x7F, encodeMax31856Cjto(7.9375f));
  TEST_ASSERT_EQUAL_HEX8(0x7F, encodeMax31856Cjto(10.0f));  // clamped
  TEST_ASSERT_EQUAL_HEX8(0x00, encodeMax31856Cjto(NAN));

  // ZCL Multistate Output 1..8 <-> ThermocoupleType roundtrip
  TEST_ASSERT_EQUAL_UINT16(4, thermocoupleTypeToZclState(ThermocoupleType::K));
  TEST_ASSERT_EQUAL(ThermocoupleType::K, zclStateToThermocoupleType(4));
  TEST_ASSERT_EQUAL(ThermocoupleType::B, zclStateToThermocoupleType(1));
  TEST_ASSERT_EQUAL(ThermocoupleType::T, zclStateToThermocoupleType(8));
  // Out-of-bounds falls back safely to K
  TEST_ASSERT_EQUAL(ThermocoupleType::K, zclStateToThermocoupleType(0));
  TEST_ASSERT_EQUAL(ThermocoupleType::K, zclStateToThermocoupleType(99));
  TEST_ASSERT_FALSE(isValidZclTcState(0));
  TEST_ASSERT_TRUE(isValidZclTcState(1));
  TEST_ASSERT_TRUE(isValidZclTcState(8));
  TEST_ASSERT_FALSE(isValidZclTcState(9));
}

void test_median_filter_rejects_emi_spike() {
  MedianFilter3 filter;
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -50.0f, filter.update(-50.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -49.5f, filter.update(-49.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -49.0f, filter.update(1200.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -49.0f, filter.update(-49.25f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -49.25f, filter.update(-49.5f));
}

static int runAllTests() {
  UNITY_BEGIN();
  RUN_TEST(test_decode_tc_datasheet_vectors);
  RUN_TEST(test_decode_cj_positive_and_negative);
  RUN_TEST(test_decode_burst_ok_full_range);
  RUN_TEST(test_decode_burst_faults_and_spi_errors);
  RUN_TEST(test_register_builders_and_tc_type_mapping);
  RUN_TEST(test_median_filter_rejects_emi_spike);
  return UNITY_END();
}

#ifdef ARDUINO
#include <Arduino.h>
void setup() {
  Serial.begin(115200);
  delay(1500);
  runAllTests();
}
void loop() { delay(1000); }
#else
int main(int, char**) {
  return runAllTests();
}
#endif
