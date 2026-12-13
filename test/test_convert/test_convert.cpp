#include <unity.h>

#include "convert.h"
#include "packet.h"

void setUp() {}
void tearDown() {}

// --- SHT45 -------------------------------------------------------------------

static void test_sht45_temperature_endpoints() {
    TEST_ASSERT_EQUAL_INT16(-4500, convertSht45Temperature(0));
    TEST_ASSERT_EQUAL_INT16(13000, convertSht45Temperature(65535));
}

static void test_sht45_humidity_endpoints() {
    TEST_ASSERT_EQUAL_INT16(-600, convertSht45Humidity(0));
    TEST_ASSERT_EQUAL_INT16(11900, convertSht45Humidity(65535));
}

// Mid-scale, then words whose exact value falls just short of a whole
// hundredth, where truncating instead of rounding would read one low.
static void test_sht45_temperature_mid_scale_and_rounding() {
    TEST_ASSERT_EQUAL_INT16(4250, convertSht45Temperature(32768));   // 42.5013 °C
    TEST_ASSERT_EQUAL_INT16(-1234, convertSht45Temperature(12230));  // -12.3419 °C
}

static void test_sht45_humidity_mid_scale_and_rounding() {
    TEST_ASSERT_EQUAL_INT16(5650, convertSht45Humidity(32768));  // 56.5010 %RH
    TEST_ASSERT_EQUAL_INT16(5000, convertSht45Humidity(29359));  // 49.9987 %RH
}

static void test_sht45_humidity_above_100_is_not_clamped() {
    TEST_ASSERT_EQUAL_INT16(10150, convertSht45Humidity(56360));  // 101.4998 %RH
}

// --- ADC ---------------------------------------------------------------------

static void test_adc_millivolts() {
    TEST_ASSERT_EQUAL_UINT16(0, convertAdcMillivolts(0));
    TEST_ASSERT_EQUAL_UINT16(3599, convertAdcMillivolts(4095));  // 3599.1, truncated
    TEST_ASSERT_EQUAL_UINT16(2160, convertAdcMillivolts(2458));  // 2160.4, truncated
}

// These follow PACK_DIVIDER_RATIO in convert.cpp at its uncalibrated 2.0.
static void test_pack_millivolts() {
    TEST_ASSERT_EQUAL_UINT16(0, convertPackMillivolts(0));
    TEST_ASSERT_EQUAL_UINT16(7198, convertPackMillivolts(4095));
    TEST_ASSERT_EQUAL_UINT16(4320, convertPackMillivolts(2458));
}

// --- Reset reason ------------------------------------------------------------

// Short names for the register bits, so each case below fits on one line.
static const uint32_t RESETPIN = CONVERT_RESETREAS_RESETPIN;
static const uint32_t DOG      = CONVERT_RESETREAS_DOG;
static const uint32_t SREQ     = CONVERT_RESETREAS_SREQ;
static const uint32_t LOCKUP   = CONVERT_RESETREAS_LOCKUP;

static void test_reset_reason_with_no_bit_is_power_on() {
    TEST_ASSERT_EQUAL_UINT8(PACKET_RESET_POWER_ON, convertResetReason(0));
}

static void test_reset_reason_from_each_bit_alone() {
    TEST_ASSERT_EQUAL_UINT8(PACKET_RESET_PIN,      convertResetReason(RESETPIN));
    TEST_ASSERT_EQUAL_UINT8(PACKET_RESET_WATCHDOG, convertResetReason(DOG));
    TEST_ASSERT_EQUAL_UINT8(PACKET_RESET_SOFTWARE, convertResetReason(SREQ));
    TEST_ASSERT_EQUAL_UINT8(PACKET_RESET_LOCKUP,   convertResetReason(LOCKUP));
}

static void test_reset_reason_from_an_unknown_bit_is_other() {
    TEST_ASSERT_EQUAL_UINT8(PACKET_RESET_OTHER, convertResetReason(1ul << 16));
}

static void test_reset_reason_with_several_bits_takes_the_first() {
    TEST_ASSERT_EQUAL_UINT8(PACKET_RESET_WATCHDOG, convertResetReason(DOG | SREQ));
    TEST_ASSERT_EQUAL_UINT8(PACKET_RESET_PIN,      convertResetReason(RESETPIN | LOCKUP));
    TEST_ASSERT_EQUAL_UINT8(PACKET_RESET_SOFTWARE, convertResetReason(SREQ | LOCKUP));
    TEST_ASSERT_EQUAL_UINT8(PACKET_RESET_SOFTWARE, convertResetReason(SREQ | (1ul << 18)));
    TEST_ASSERT_EQUAL_UINT8(PACKET_RESET_PIN,      convertResetReason(0xFFFFFFFFul));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_sht45_temperature_endpoints);
    RUN_TEST(test_sht45_humidity_endpoints);
    RUN_TEST(test_sht45_temperature_mid_scale_and_rounding);
    RUN_TEST(test_sht45_humidity_mid_scale_and_rounding);
    RUN_TEST(test_sht45_humidity_above_100_is_not_clamped);
    RUN_TEST(test_adc_millivolts);
    RUN_TEST(test_pack_millivolts);
    RUN_TEST(test_reset_reason_with_no_bit_is_power_on);
    RUN_TEST(test_reset_reason_from_each_bit_alone);
    RUN_TEST(test_reset_reason_from_an_unknown_bit_is_other);
    RUN_TEST(test_reset_reason_with_several_bits_takes_the_first);
    return UNITY_END();
}
