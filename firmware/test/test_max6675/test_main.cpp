#include <unity.h>
#include <cmath>
#include "Max6675Parser.h"

static uint16_t encodeValidTemp(float celsius) {
  const uint16_t counts = static_cast<uint16_t>(std::lround(celsius / 0.25f)) & 0x0FFFu;
  return static_cast<uint16_t>(counts << 3);
}

void test_decode_room_temp() {
  const auto r = decodeMax6675Raw(encodeValidTemp(25.25f));
  TEST_ASSERT_EQUAL(Max6675Status::Ok, r.status);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 25.25f, r.celsius);
}

void test_decode_above_zigbee_0402_ceiling() {
  // 327.75 C and 650.50 C both exceed ZCL 0x0402 max (327.67 C)
  const auto r1 = decodeMax6675Raw(encodeValidTemp(327.75f));
  TEST_ASSERT_EQUAL(Max6675Status::Ok, r1.status);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 327.75f, r1.celsius);

  const auto r2 = decodeMax6675Raw(encodeValidTemp(650.50f));
  TEST_ASSERT_EQUAL(Max6675Status::Ok, r2.status);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 650.50f, r2.celsius);
}

void test_decode_max_temp_1023_75() {
  const auto r = decodeMax6675Raw(0x7FF8u);
  TEST_ASSERT_EQUAL(Max6675Status::Ok, r.status);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1023.75f, r.celsius);
}

void test_decode_zero_c_with_bit0_high() {
  // 0.00 C with bit 0 (three-state) high is valid, whereas 0x0000 is SPI bus error
  const auto r = decodeMax6675Raw(0x0001u);
  TEST_ASSERT_EQUAL(Max6675Status::Ok, r.status);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, r.celsius);
}

void test_decode_open_thermocouple_fault() {
  const uint16_t raw = encodeValidTemp(100.0f) | 0x0004u; // Bit 2 = 1
  const auto r = decodeMax6675Raw(raw);
  TEST_ASSERT_EQUAL(Max6675Status::OpenThermocouple, r.status);
  TEST_ASSERT_TRUE(std::isnan(r.celsius));
}

void test_decode_spi_bus_errors() {
  TEST_ASSERT_EQUAL(Max6675Status::SpiError, decodeMax6675Raw(0x0000u).status);
  TEST_ASSERT_EQUAL(Max6675Status::SpiError, decodeMax6675Raw(0xFFFFu).status);
  TEST_ASSERT_EQUAL(Max6675Status::SpiError, decodeMax6675Raw(0x8008u).status); // Bit 15 must be 0
  TEST_ASSERT_EQUAL(Max6675Status::SpiError, decodeMax6675Raw(0x000Au).status); // Bit 1 must be 0
}

void test_median_filter_rejects_emi_spike() {
  MedianFilter3 filter;
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 400.0f, filter.update(400.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 400.5f, filter.update(401.0f));
  // Single huge EMI spike should be completely rejected by median of {400, 401, 999}
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 401.0f, filter.update(999.0f));
  // Next normal reading: median of {401, 999, 400.5} = 401.0
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 401.0f, filter.update(400.5f));
  // Next normal reading: median of {999, 400.5, 400.25} = 400.5
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 400.5f, filter.update(400.25f));

  filter.reset();
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 22.5f, filter.update(22.5f));
}

static int runAllTests() {
  UNITY_BEGIN();
  RUN_TEST(test_decode_room_temp);
  RUN_TEST(test_decode_above_zigbee_0402_ceiling);
  RUN_TEST(test_decode_max_temp_1023_75);
  RUN_TEST(test_decode_zero_c_with_bit0_high);
  RUN_TEST(test_decode_open_thermocouple_fault);
  RUN_TEST(test_decode_spi_bus_errors);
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

void loop() {
  delay(1000);
}
#else
int main(int, char**) {
  return runAllTests();
}
#endif
