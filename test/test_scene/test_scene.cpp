#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "packet.h"
#include "scene.h"
#include "units.h"

// The rx-display scenarios that have no hardware in them: which unit is shown
// large, every string the panel shows, and that every line fits the panel's
// 42 columns.

static const uint32_t I0_S = unitIntervalS(0);
static const uint32_t I1_S = unitIntervalS(1);

static SceneInput in;
static SceneText  text;

void setUp() {
    memset(&in, 0, sizeof(in));
    memset(&text, 0, sizeof(text));
    in.rail_mv = 3320;
    in.usb     = true;
}
void tearDown() {}

// Unit `u` last heard `age_s` ago with a packet carrying every value.
static void heard(uint8_t u, int16_t temperature, int16_t humidity, uint32_t age_s = 10) {
    SceneUnit &s          = in.units[u];
    s.heard               = true;
    s.age_s               = age_s;
    s.rssi_dbm            = -21;
    s.packet.unit_id      = u;
    s.packet.sequence     = 123456;
    s.packet.mask         = PACKET_KNOWN_MASK;
    s.packet.temperature  = temperature;
    s.packet.humidity     = humidity;
    s.packet.pack_mv      = 4030;
}

static const char *formatted(void (*format)(int16_t, char *, size_t), int16_t value) {
    static char buf[16];
    format(value, buf, sizeof(buf));
    return buf;
}

// The table's lines, top to bottom, as scene.h lists them. Its columns are
// each built transmitter's, from TX0, then the receiver's.
enum { HEADER, VOLTS, RSSI, PACKET, AGE, DEGREES };
static const uint8_t RX_COLUMN = UNITS_BUILT;

// Column `c`'s field in table line `l`, all SCENE_UNIT_COLUMNS of it.
static void assertField(const char *expected, uint8_t l, uint8_t c) {
    TEST_ASSERT_EQUAL_STRING_LEN(expected,
                                 text.table[l] + SCENE_LABEL_COLUMNS + c * SCENE_UNIT_COLUMNS,
                                 SCENE_UNIT_COLUMNS);
}

static void assertTable(const char *const expected[SCENE_TABLE_LINES]) {
    for (uint8_t l = 0; l < SCENE_TABLE_LINES; l++) {
        TEST_ASSERT_EQUAL_STRING(expected[l], text.table[l]);
    }
}

// --- The coldest recent transmitter is shown large -----------------------------

static void test_two_candidates_show_the_colder_with_its_own_humidity() {
    heard(0, 1240, 6100);
    heard(1, 980, 7000);
    sceneCompose(in, &text);
    TEST_ASSERT_EQUAL_INT8(1, text.shown);
    TEST_ASSERT_EQUAL_STRING("+9.8", text.temperature);
    TEST_ASSERT_EQUAL_STRING("70", text.humidity);
}

static void test_a_colder_unit_gone_quiet_is_not_a_candidate() {
    heard(0, 1240, 6100);
    heard(1, 980, 7000, 2 * I1_S - 1);
    TEST_ASSERT_EQUAL_INT8(1, sceneSelect(in));

    in.units[1].age_s = 2 * I1_S;
    TEST_ASSERT_EQUAL_INT8(0, sceneSelect(in));
}

static void test_a_packet_without_the_sht45_values_is_not_a_candidate() {
    heard(0, 1240, 6100);
    heard(1, 980, 7000);
    in.units[1].packet.mask = PACKET_HAS_PACK_VOLTAGE;
    TEST_ASSERT_EQUAL_INT8(0, sceneSelect(in));

    in.units[1].packet.mask = PACKET_HAS_TEMPERATURE | PACKET_HAS_PACK_VOLTAGE;
    TEST_ASSERT_EQUAL_INT8(0, sceneSelect(in));
}

static void test_the_choice_is_made_again_at_every_refresh() {
    heard(0, 1240, 6100);
    heard(1, 980, 7000);
    sceneCompose(in, &text);
    TEST_ASSERT_EQUAL_INT8(1, text.shown);

    in.units[0].packet.temperature = 950;
    sceneCompose(in, &text);
    TEST_ASSERT_EQUAL_INT8(0, text.shown);
    TEST_ASSERT_EQUAL_STRING("+9.5", text.temperature);
    TEST_ASSERT_EQUAL_STRING("61", text.humidity);
}

static void test_equal_temperatures_go_to_the_lower_id() {
    heard(0, 980, 6100);
    heard(1, 980, 7000);
    TEST_ASSERT_EQUAL_INT8(0, sceneSelect(in));
}

static void test_an_unbuilt_unit_is_never_a_candidate() {
    TEST_ASSERT_FALSE(UNITS[2].built);
    heard(0, 1240, 6100);
    heard(2, -500, 5000);
    TEST_ASSERT_EQUAL_INT8(0, sceneSelect(in));
}

// --- No candidate shows placeholders -------------------------------------------

static void test_every_transmitter_silent_shows_placeholders_not_old_values() {
    heard(0, 1240, 6100, 2 * I0_S);
    heard(1, 980, 7000, 5000);
    sceneCompose(in, &text);
    TEST_ASSERT_EQUAL_INT8(-1, text.shown);
    TEST_ASSERT_EQUAL_STRING("--.-", text.temperature);
    TEST_ASSERT_EQUAL_STRING("--", text.humidity);

    memset(&in.units, 0, sizeof(in.units));  // nothing heard since boot
    sceneCompose(in, &text);
    TEST_ASSERT_EQUAL_STRING("--.-", text.temperature);
    TEST_ASSERT_EQUAL_STRING("--", text.humidity);
}

// --- Resolution of the large reading -------------------------------------------

static void test_temperatures_round_to_tenths_half_away_from_zero_and_are_signed() {
    TEST_ASSERT_EQUAL_STRING("+24.9", formatted(sceneTenths, 2485));
    TEST_ASSERT_EQUAL_STRING("-0.1", formatted(sceneTenths, -5));
    TEST_ASSERT_EQUAL_STRING("0.0", formatted(sceneTenths, -4));
    TEST_ASSERT_EQUAL_STRING("0.0", formatted(sceneTenths, 4));
    TEST_ASSERT_EQUAL_STRING("+0.1", formatted(sceneTenths, 5));
    TEST_ASSERT_EQUAL_STRING("-12.3", formatted(sceneTenths, -1234));
    TEST_ASSERT_EQUAL_STRING("-45.0", formatted(sceneTenths, -4500));
}

static void test_the_table_agrees_with_the_large_reading() {
    heard(0, 1234, 6100);
    sceneCompose(in, &text);
    TEST_ASSERT_EQUAL_INT8(0, text.shown);
    TEST_ASSERT_EQUAL_STRING("+12.3", text.temperature);
    assertField("  +12.3", DEGREES, 0);
}

static void test_humidity_beyond_the_range_is_clamped() {
    TEST_ASSERT_EQUAL_STRING("100", formatted(scenePercent, 11900));
    TEST_ASSERT_EQUAL_STRING("0", formatted(scenePercent, -600));
}

static void test_humidity_rounds_to_a_whole_percent() {
    TEST_ASSERT_EQUAL_STRING("57", formatted(scenePercent, 5650));
    TEST_ASSERT_EQUAL_STRING("56", formatted(scenePercent, 5649));
    TEST_ASSERT_EQUAL_STRING("100", formatted(scenePercent, 9950));
}

// --- The table ------------------------------------------------------------------

static void test_the_header_and_a_marked_column_line_up() {
    heard(0, 2485, 5650, 45);
    sceneCompose(in, &text);
    const char *const table[SCENE_TABLE_LINES] = {
        "      <TX0    TX1     RX",
        "V     4.03     --   3.32",
        "dBm    -21     --     --",
        "pkt 123456     --  0h00m",
        "age   45 s     --    USB",
        "\x7F" "C   +24.9     --",
    };
    assertTable(table);
}

static void test_a_unit_never_heard_shows_dashes_throughout() {
    heard(0, 1240, 6100);
    sceneCompose(in, &text);
    assertField("    TX1", HEADER, 1);
    for (uint8_t l = VOLTS; l < SCENE_TABLE_LINES; l++) {
        assertField("     --", l, 1);
    }
}

static void test_a_left_out_pack_voltage_shows_dashes_and_the_rest() {
    heard(0, 1240, 6100, 45);
    in.units[0].packet.mask = PACKET_HAS_TEMPERATURE | PACKET_HAS_HUMIDITY;
    sceneCompose(in, &text);
    assertField("   <TX0", HEADER, 0);
    assertField("     --", VOLTS, 0);
    assertField("    -21", RSSI, 0);
    assertField(" 123456", PACKET, 0);
    assertField("   45 s", AGE, 0);
    assertField("  +12.4", DEGREES, 0);
}

static void test_a_packet_without_the_sht45_values_shows_dashes_for_its_temperature() {
    heard(0, 1240, 6100, 45);
    in.units[0].packet.mask = PACKET_HAS_PACK_VOLTAGE;
    sceneCompose(in, &text);
    assertField("    TX0", HEADER, 0);
    assertField("   4.03", VOLTS, 0);
    assertField("     --", DEGREES, 0);
}

static void test_only_the_column_shown_large_is_marked() {
    heard(0, 1240, 6100);
    heard(1, 980, 7000);
    sceneCompose(in, &text);
    TEST_ASSERT_EQUAL_INT8(1, text.shown);
    TEST_ASSERT_EQUAL_STRING("       TX0   <TX1     RX", text.table[HEADER]);
}

// The receiver's column has no °C, so that line ends after the last
// transmitter's column.
static void test_a_column_per_built_transmitter_then_the_receiver() {
    sceneCompose(in, &text);
    uint8_t column = 0;
    for (uint8_t u = 0; u < UNIT_COUNT; u++) {
        if (UNITS[u].built) {
            char id[8];
            snprintf(id, sizeof(id), "    TX%u", u);
            assertField(id, HEADER, column++);
        }
    }
    TEST_ASSERT_EQUAL_UINT8(RX_COLUMN, column);
    assertField("     RX", HEADER, RX_COLUMN);
    TEST_ASSERT_EQUAL_size_t(SCENE_TABLE_COLUMNS, strlen(text.table[HEADER]));
    TEST_ASSERT_EQUAL_size_t(SCENE_LABEL_COLUMNS + UNITS_BUILT * SCENE_UNIT_COLUMNS,
                             strlen(text.table[DEGREES]));
}

static void test_the_receiver_column_on_usb_and_on_its_battery() {
    in.noise_valid = true;
    in.noise_dbm   = -104;
    in.uptime_s    = (12 * 24 + 3) * 3600 + 59;
    sceneCompose(in, &text);
    assertField("     RX", HEADER, RX_COLUMN);
    assertField("   3.32", VOLTS, RX_COLUMN);
    assertField("   -104", RSSI, RX_COLUMN);
    assertField(" 12d03h", PACKET, RX_COLUMN);
    assertField("    USB", AGE, RX_COLUMN);

    in.usb = false;
    sceneCompose(in, &text);
    assertField("    BAT", AGE, RX_COLUMN);
}

static void test_the_receiver_column_before_any_noise_floor() {
    sceneCompose(in, &text);
    assertField("     --", RSSI, RX_COLUMN);
    assertField("  0h00m", PACKET, RX_COLUMN);
}

// --- A unit not tracked has its column boxed -------------------------------------

static void test_a_unit_searched_for_is_boxed_and_keeps_its_last_values() {
    heard(0, 1240, 6100, 3 * 3600);
    in.units[0].searching = true;
    heard(1, 980, 7000);
    sceneCompose(in, &text);
    TEST_ASSERT_EQUAL_HEX8(1u << 0, text.boxed);
    assertField("    TX0", HEADER, 0);
    assertField("   4.03", VOLTS, 0);
    assertField("    -21", RSSI, 0);
    assertField(" 123456", PACKET, 0);
    assertField("    3 h", AGE, 0);
    assertField("  +12.4", DEGREES, 0);
}

static void test_a_tracked_unit_is_not_boxed() {
    heard(0, 1240, 6100);
    heard(1, 980, 7000);
    sceneCompose(in, &text);
    TEST_ASSERT_EQUAL_HEX8(0, text.boxed);
}

static void test_a_unit_never_heard_and_searched_for_is_boxed_with_dashes_throughout() {
    heard(0, 1240, 6100);
    in.units[1].searching = true;
    sceneCompose(in, &text);
    TEST_ASSERT_EQUAL_HEX8(1u << 1, text.boxed);
    assertField("    TX1", HEADER, 1);
    for (uint8_t l = VOLTS; l < SCENE_TABLE_LINES; l++) {
        assertField("     --", l, 1);
    }
}

static void test_both_transmitters_searched_for_are_both_boxed() {
    in.units[0].searching = true;
    in.units[1].searching = true;
    sceneCompose(in, &text);
    TEST_ASSERT_EQUAL_HEX8((1u << 0) | (1u << 1), text.boxed);
}

// Every unit searching, the one not built included, boxes the built columns
// and nothing past them.
static void test_only_built_units_have_a_column_to_box() {
    TEST_ASSERT_FALSE(UNITS[2].built);
    for (uint8_t u = 0; u < UNIT_COUNT; u++) {
        in.units[u].searching = true;
    }
    sceneCompose(in, &text);
    TEST_ASSERT_EQUAL_HEX8((1u << UNITS_BUILT) - 1, text.boxed);
}

// --- Ages, uptime, voltages -----------------------------------------------------

static void test_ages_step_from_seconds_to_minutes_to_hours_to_days() {
    char buf[16];
    const struct {
        uint32_t    s;
        const char *text;
    } cases[] = {
        {0, "0 s"},         {119, "119 s"},     {120, "2 m"},
        {7199, "119 m"},    {7200, "2 h"},      {172799, "47 h"},
        {172800, "2 d"},    {4294967295u, "49710 d"},
    };
    for (const auto &c : cases) {
        sceneAge(c.s, buf, sizeof(buf));
        TEST_ASSERT_EQUAL_STRING(c.text, buf);
    }
}

static void test_uptime_reads_hours_and_minutes_then_days_and_hours_then_days() {
    char buf[16];
    const struct {
        uint64_t    s;
        const char *text;
    } cases[] = {
        {0, "0h00m"},
        {5 * 3600 + 7 * 60, "5h07m"},
        {23 * 3600 + 59 * 60 + 59, "23h59m"},
        {86400, "1d00h"},
        {12 * 86400 + 5 * 3600, "12d05h"},
        {100 * 86400 - 1, "99d23h"},
        {100 * 86400, "100d"},
        {150 * 86400, "150d"},
    };
    for (const auto &c : cases) {
        sceneUptime(c.s, buf, sizeof(buf));
        TEST_ASSERT_EQUAL_STRING(c.text, buf);
    }
}

// Fifty days is past the 48.5-day tick wrap; the uptime arrives here in 64-bit
// seconds and keeps counting.
static void test_fifty_days_up_reads_50_days() {
    in.uptime_s = 50ull * 86400 + 7 * 3600;
    sceneCompose(in, &text);
    assertField(" 50d07h", PACKET, RX_COLUMN);
}

static void test_volts_have_two_decimals() {
    char buf[8];
    sceneVolts(4034, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("4.03", buf);
    sceneVolts(4035, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("4.04", buf);
    sceneVolts(3300, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("3.30", buf);
}

// --- Link counters --------------------------------------------------------------

static void test_the_counters_line_and_a_missed_window() {
    in.heard  = 2880;
    in.missed = 3;
    sceneCompose(in, &text);
    TEST_ASSERT_EQUAL_STRING("heard 2880  missed 3  CRC bad 0", text.counters);

    in.missed++;
    sceneCompose(in, &text);
    TEST_ASSERT_EQUAL_STRING("heard 2880  missed 4  CRC bad 0", text.counters);
}

// --- Every line fits the panel --------------------------------------------------

// The spec's widest rows, at the columns' caps (_spec/receiver-display.md, "The
// Diagnostics Table"). The marked column was heard within two intervals, so the
// age's cap is in TX1's.
static void test_every_line_at_its_widest_values_fits_42_columns() {
    heard(0, -4500, 10000, 0);
    heard(1, 13000, 10000, 999 * 86400);
    for (uint8_t u = 0; u < 2; u++) {
        in.units[u].packet.pack_mv  = 7200;
        in.units[u].packet.sequence = 999999;
        in.units[u].rssi_dbm        = -138;
    }
    in.rail_mv     = 3300;
    in.noise_valid = true;
    in.noise_dbm   = -138;
    in.uptime_s    = 100ull * 86400 - 1;
    in.heard       = 9999999;
    in.missed      = 99999;
    in.crc_failed  = 99999;
    sceneCompose(in, &text);

    TEST_ASSERT_EQUAL_INT8(0, text.shown);
    const char *const table[SCENE_TABLE_LINES] = {
        "      <TX0    TX1     RX",
        "V     7.20   7.20   3.30",
        "dBm   -138   -138   -138",
        "pkt 999999 999999 99d23h",
        "age    0 s  999 d    USB",
        "\x7F" "C   -45.0 +130.0",
    };
    assertTable(table);
    TEST_ASSERT_EQUAL_STRING("heard 9999999  missed 99999  CRC bad 99999", text.counters);

    TEST_ASSERT_EQUAL_size_t(SCENE_TABLE_COLUMNS, strlen(text.table[HEADER]));
    for (uint8_t l = 0; l < SCENE_TABLE_LINES; l++) {
        TEST_ASSERT_TRUE(strlen(text.table[l]) <= SCENE_COLUMNS);
    }
    TEST_ASSERT_EQUAL_size_t(SCENE_COLUMNS, strlen(text.counters));
}

static void test_a_value_wider_than_its_column_shifts_only_its_own_line() {
    heard(0, 2485, 5650, 45);
    heard(1, 2485, 5650, 45);
    in.units[0].packet.sequence = 12345678;
    sceneCompose(in, &text);
    const char *const table[SCENE_TABLE_LINES] = {
        "      <TX0    TX1     RX",
        "V     4.03   4.03   3.32",
        "dBm    -21    -21     --",
        "pkt12345678 123456  0h00m",
        "age   45 s   45 s    USB",
        "\x7F" "C   +24.9  +24.9",
    };
    assertTable(table);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_two_candidates_show_the_colder_with_its_own_humidity);
    RUN_TEST(test_a_colder_unit_gone_quiet_is_not_a_candidate);
    RUN_TEST(test_a_packet_without_the_sht45_values_is_not_a_candidate);
    RUN_TEST(test_the_choice_is_made_again_at_every_refresh);
    RUN_TEST(test_equal_temperatures_go_to_the_lower_id);
    RUN_TEST(test_an_unbuilt_unit_is_never_a_candidate);
    RUN_TEST(test_every_transmitter_silent_shows_placeholders_not_old_values);
    RUN_TEST(test_temperatures_round_to_tenths_half_away_from_zero_and_are_signed);
    RUN_TEST(test_the_table_agrees_with_the_large_reading);
    RUN_TEST(test_humidity_beyond_the_range_is_clamped);
    RUN_TEST(test_humidity_rounds_to_a_whole_percent);
    RUN_TEST(test_the_header_and_a_marked_column_line_up);
    RUN_TEST(test_a_unit_never_heard_shows_dashes_throughout);
    RUN_TEST(test_a_left_out_pack_voltage_shows_dashes_and_the_rest);
    RUN_TEST(test_a_packet_without_the_sht45_values_shows_dashes_for_its_temperature);
    RUN_TEST(test_only_the_column_shown_large_is_marked);
    RUN_TEST(test_a_column_per_built_transmitter_then_the_receiver);
    RUN_TEST(test_the_receiver_column_on_usb_and_on_its_battery);
    RUN_TEST(test_the_receiver_column_before_any_noise_floor);
    RUN_TEST(test_a_unit_searched_for_is_boxed_and_keeps_its_last_values);
    RUN_TEST(test_a_tracked_unit_is_not_boxed);
    RUN_TEST(test_a_unit_never_heard_and_searched_for_is_boxed_with_dashes_throughout);
    RUN_TEST(test_both_transmitters_searched_for_are_both_boxed);
    RUN_TEST(test_only_built_units_have_a_column_to_box);
    RUN_TEST(test_ages_step_from_seconds_to_minutes_to_hours_to_days);
    RUN_TEST(test_uptime_reads_hours_and_minutes_then_days_and_hours_then_days);
    RUN_TEST(test_fifty_days_up_reads_50_days);
    RUN_TEST(test_volts_have_two_decimals);
    RUN_TEST(test_the_counters_line_and_a_missed_window);
    RUN_TEST(test_every_line_at_its_widest_values_fits_42_columns);
    RUN_TEST(test_a_value_wider_than_its_column_shifts_only_its_own_line);
    return UNITY_END();
}
