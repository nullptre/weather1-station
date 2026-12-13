#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "packet.h"

// The radio-packet scenarios the codec can show. The sequence-number and
// framing scenarios belong to the cycle and the radio, not to this module.

void setUp() {}
void tearDown() {}

// --- Header layout -----------------------------------------------------------

static void test_packet_258_after_power_on_with_no_values() {
    Packet p = {};
    p.unit_id      = 0;
    p.sequence     = 258;
    p.reset_reason = PACKET_RESET_POWER_ON;
    p.mask         = 0;

    uint8_t buf[PACKET_MAX_LEN];
    const uint8_t expected[] = {0x01, 0x00, 0x02, 0x01, 0x00, 0x00, 0x00, 0x00};
    TEST_ASSERT_EQUAL_size_t(sizeof(expected), packetEncode(&p, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, buf, sizeof(expected));
}

// 258 reaches only bytes 2 and 3; this one reaches all four sequence bytes.
static void test_sequence_is_little_endian_in_all_four_bytes() {
    Packet p = {};
    p.unit_id  = 0x2A;
    p.sequence = 0x12345678;

    uint8_t buf[PACKET_MAX_LEN];
    const uint8_t expected[] = {0x01, 0x2A, 0x78, 0x56, 0x34, 0x12, 0x00, 0x00};
    TEST_ASSERT_EQUAL_size_t(sizeof(expected), packetEncode(&p, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, buf, sizeof(expected));
}

// --- Values in physical units ------------------------------------------------

static void test_temperature_below_zero() {
    Packet p = {};
    p.mask        = PACKET_HAS_TEMPERATURE;
    p.temperature = -1234;  // -12.34 °C

    uint8_t buf[PACKET_MAX_LEN];
    const uint8_t expected[] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01,
                                0x2E, 0xFB};
    TEST_ASSERT_EQUAL_size_t(sizeof(expected), packetEncode(&p, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, buf, sizeof(expected));

    Packet out;
    TEST_ASSERT_TRUE(packetDecode(buf, sizeof(expected), &out));
    TEST_ASSERT_EQUAL_INT16(-1234, out.temperature);
}

static void test_humidity_above_100_is_carried_unclamped() {
    Packet p = {};
    p.mask     = PACKET_HAS_HUMIDITY;
    p.humidity = 10150;  // 101.50 %RH

    uint8_t buf[PACKET_MAX_LEN];
    const uint8_t expected[] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02,
                                0xA6, 0x27};
    TEST_ASSERT_EQUAL_size_t(sizeof(expected), packetEncode(&p, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, buf, sizeof(expected));

    Packet out;
    TEST_ASSERT_TRUE(packetDecode(buf, sizeof(expected), &out));
    TEST_ASSERT_EQUAL_INT16(10150, out.humidity);
}

static void test_pack_voltage() {
    Packet p = {};
    p.mask    = PACKET_HAS_PACK_VOLTAGE;
    p.pack_mv = 4321;

    uint8_t buf[PACKET_MAX_LEN];
    const uint8_t expected[] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04,
                                0xE1, 0x10};
    TEST_ASSERT_EQUAL_size_t(sizeof(expected), packetEncode(&p, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, buf, sizeof(expected));

    Packet out;
    TEST_ASSERT_TRUE(packetDecode(buf, sizeof(expected), &out));
    TEST_ASSERT_EQUAL_UINT16(4321, out.pack_mv);
}

// --- Presence mask and value order -------------------------------------------

// The struct holds a temperature and a humidity too, but the mask says only the
// pack voltage is valid, so only it goes out.
static void test_only_the_pack_voltage() {
    Packet p = {};
    p.mask        = PACKET_HAS_PACK_VOLTAGE;
    p.temperature = 2000;
    p.humidity    = 5000;
    p.pack_mv     = 4321;

    uint8_t buf[PACKET_MAX_LEN];
    const size_t len = packetEncode(&p, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_size_t(PACKET_HEADER_LEN + 2, len);
    TEST_ASSERT_EQUAL_HEX8(0x04, buf[7]);
    TEST_ASSERT_EQUAL_HEX8(0xE1, buf[8]);
    TEST_ASSERT_EQUAL_HEX8(0x10, buf[9]);
}

static void test_all_three_values_in_bit_order() {
    Packet p = {};
    p.mask        = PACKET_HAS_TEMPERATURE | PACKET_HAS_HUMIDITY |
                    PACKET_HAS_PACK_VOLTAGE;
    p.temperature = -1234;
    p.humidity    = 10150;
    p.pack_mv     = 4321;

    uint8_t buf[PACKET_MAX_LEN];
    const uint8_t expected[] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07,
                                0x2E, 0xFB, 0xA6, 0x27, 0xE1, 0x10};
    TEST_ASSERT_EQUAL_size_t(PACKET_HEADER_LEN + 6, sizeof(expected));
    TEST_ASSERT_EQUAL_size_t(sizeof(expected), packetEncode(&p, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, buf, sizeof(expected));
}

// --- Growth by new mask bits -------------------------------------------------

static void test_decoder_ignores_a_newer_quantity_and_trailing_bytes() {
    const uint8_t buf[] = {
        0x01, 0x05, 0x2A, 0x00, 0x00, 0x00, 0x02, 0x0F,  // bits 0-3 set
        0x2E, 0xFB, 0xA6, 0x27, 0xE1, 0x10,              // bits 0-2's values
        0x34, 0x12,                                      // bit 3's value
        0xAA, 0xBB, 0xCC,                                // anything after
    };

    Packet out;
    TEST_ASSERT_TRUE(packetDecode(buf, sizeof(buf), &out));
    TEST_ASSERT_EQUAL_UINT8(5, out.unit_id);
    TEST_ASSERT_EQUAL_UINT32(42, out.sequence);
    TEST_ASSERT_EQUAL_UINT8(PACKET_RESET_WATCHDOG, out.reset_reason);
    TEST_ASSERT_EQUAL_HEX8(0x07, out.mask);
    TEST_ASSERT_EQUAL_INT16(-1234, out.temperature);
    TEST_ASSERT_EQUAL_INT16(10150, out.humidity);
    TEST_ASSERT_EQUAL_UINT16(4321, out.pack_mv);

    // Only the known values have to be there: a packet that stops right after
    // them is still whole to this decoder.
    TEST_ASSERT_TRUE(packetDecode(buf, PACKET_HEADER_LEN + 6, &out));
    TEST_ASSERT_EQUAL_HEX8(0x07, out.mask);
    TEST_ASSERT_EQUAL_UINT16(4321, out.pack_mv);
}

// --- Malformed packets are rejected ------------------------------------------

static void test_rejects_an_unknown_version() {
    const uint8_t buf[] = {0x02, 0x00, 0x02, 0x01, 0x00, 0x00, 0x00, 0x00};
    Packet out;
    TEST_ASSERT_FALSE(packetDecode(buf, sizeof(buf), &out));
}

static void test_rejects_a_packet_truncated_inside_its_values() {
    const uint8_t buf[] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07,
                           0x2E, 0xFB, 0xA6, 0x27};  // three declared, two present
    Packet out;
    TEST_ASSERT_FALSE(packetDecode(buf, sizeof(buf), &out));
}

static void test_rejects_a_packet_shorter_than_the_header() {
    const uint8_t buf[] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    Packet out;
    for (size_t len = 0; len < PACKET_HEADER_LEN; len++) {
        TEST_ASSERT_FALSE(packetDecode(buf, len, &out));
    }
    TEST_ASSERT_TRUE(packetDecode(buf, PACKET_HEADER_LEN, &out));
}

// --- Reset reason in the flags -----------------------------------------------

static void test_flags_carry_the_reset_reason() {
    Packet p = {};
    uint8_t buf[PACKET_MAX_LEN];

    p.reset_reason = PACKET_RESET_WATCHDOG;
    packetEncode(&p, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_HEX8(0x02, buf[6]);

    p.reset_reason = PACKET_RESET_POWER_ON;
    packetEncode(&p, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_HEX8(0x00, buf[6]);

    // The other flag bits are 0 going out and ignored coming in.
    p.reset_reason = 0xFA;
    packetEncode(&p, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_HEX8(0x02, buf[6]);

    buf[6] = 0xFA;
    Packet out;
    TEST_ASSERT_TRUE(packetDecode(buf, PACKET_HEADER_LEN, &out));
    TEST_ASSERT_EQUAL_UINT8(PACKET_RESET_WATCHDOG, out.reset_reason);
}

// --- Encoding round-trips ----------------------------------------------------

static void checkRoundTrip(const Packet *in) {
    char msg[64];
    snprintf(msg, sizeof(msg), "mask 0x%02X, sequence 0x%08X",
             (unsigned)in->mask, (unsigned)in->sequence);

    size_t expected_len = PACKET_HEADER_LEN;
    for (uint8_t bit = 0; bit < 3; bit++) {
        if (in->mask & (1u << bit)) {
            expected_len += 2;
        }
    }

    uint8_t buf[PACKET_MAX_LEN];
    const size_t len = packetEncode(in, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_size_t_MESSAGE(expected_len, len, msg);
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(PACKET_VERSION, buf[0], msg);

    // Pre-filled, so a field the decoder fails to write shows up as 0x5A bytes.
    Packet out;
    memset(&out, 0x5A, sizeof(out));
    TEST_ASSERT_TRUE_MESSAGE(packetDecode(buf, len, &out), msg);

    TEST_ASSERT_EQUAL_UINT8_MESSAGE(in->unit_id, out.unit_id, msg);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(in->sequence, out.sequence, msg);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(in->reset_reason, out.reset_reason, msg);
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(in->mask, out.mask, msg);

    // A value the mask leaves out is not carried, and decodes as 0.
    const bool has_t  = in->mask & PACKET_HAS_TEMPERATURE;
    const bool has_rh = in->mask & PACKET_HAS_HUMIDITY;
    const bool has_mv = in->mask & PACKET_HAS_PACK_VOLTAGE;
    TEST_ASSERT_EQUAL_INT16_MESSAGE(has_t ? in->temperature : 0, out.temperature, msg);
    TEST_ASSERT_EQUAL_INT16_MESSAGE(has_rh ? in->humidity : 0, out.humidity, msg);
    TEST_ASSERT_EQUAL_UINT16_MESSAGE(has_mv ? in->pack_mv : 0, out.pack_mv, msg);
}

static void test_every_mask_combination_round_trips_with_extreme_values() {
    for (uint8_t mask = 0; mask <= PACKET_KNOWN_MASK; mask++) {
        Packet high = {};
        high.unit_id      = 255;
        high.sequence     = 0xFFFFFFFF;
        high.reset_reason = PACKET_RESET_OTHER;
        high.mask         = mask;
        high.temperature  = INT16_MAX;
        high.humidity     = INT16_MIN;
        high.pack_mv      = 0xFFFF;
        checkRoundTrip(&high);

        Packet low = {};
        low.unit_id      = 0;
        low.sequence     = 0;
        low.reset_reason = PACKET_RESET_POWER_ON;
        low.mask         = mask;
        low.temperature  = INT16_MIN;
        low.humidity     = INT16_MAX;
        low.pack_mv      = 0;
        checkRoundTrip(&low);
    }
}

// --- Encoder limits ----------------------------------------------------------

static void test_encode_returns_0_when_cap_is_too_small() {
    Packet p = {};
    p.mask = PACKET_KNOWN_MASK;

    // Nothing is written when the packet does not fit.
    uint8_t buf[PACKET_MAX_LEN];
    memset(buf, 0xA5, sizeof(buf));
    TEST_ASSERT_EQUAL_size_t(0, packetEncode(&p, buf, PACKET_MAX_LEN - 1));
    TEST_ASSERT_EACH_EQUAL_HEX8(0xA5, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_size_t(PACKET_MAX_LEN, packetEncode(&p, buf, PACKET_MAX_LEN));

    p.mask = 0;
    TEST_ASSERT_EQUAL_size_t(0, packetEncode(&p, buf, PACKET_HEADER_LEN - 1));
    TEST_ASSERT_EQUAL_size_t(PACKET_HEADER_LEN, packetEncode(&p, buf, PACKET_HEADER_LEN));
}

static void test_encode_drops_mask_bits_it_does_not_know() {
    Packet p = {};
    uint8_t buf[PACKET_MAX_LEN];

    p.mask = 0xFF;
    TEST_ASSERT_EQUAL_size_t(PACKET_MAX_LEN, packetEncode(&p, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_HEX8(PACKET_KNOWN_MASK, buf[7]);

    p.mask = 0x08;
    TEST_ASSERT_EQUAL_size_t(PACKET_HEADER_LEN, packetEncode(&p, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_HEX8(0x00, buf[7]);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_packet_258_after_power_on_with_no_values);
    RUN_TEST(test_sequence_is_little_endian_in_all_four_bytes);
    RUN_TEST(test_temperature_below_zero);
    RUN_TEST(test_humidity_above_100_is_carried_unclamped);
    RUN_TEST(test_pack_voltage);
    RUN_TEST(test_only_the_pack_voltage);
    RUN_TEST(test_all_three_values_in_bit_order);
    RUN_TEST(test_decoder_ignores_a_newer_quantity_and_trailing_bytes);
    RUN_TEST(test_rejects_an_unknown_version);
    RUN_TEST(test_rejects_a_packet_truncated_inside_its_values);
    RUN_TEST(test_rejects_a_packet_shorter_than_the_header);
    RUN_TEST(test_flags_carry_the_reset_reason);
    RUN_TEST(test_every_mask_combination_round_trips_with_extreme_values);
    RUN_TEST(test_encode_returns_0_when_cap_is_too_small);
    RUN_TEST(test_encode_drops_mask_bits_it_does_not_know);
    return UNITY_END();
}
