#include <unity.h>

#include "convert.h"
#include "cycle.h"
#include "fakes.h"
#include "interval.h"
#include "packet.h"
#include "schedule.h"
#include "unit_config.h"

// The tx-cycle scenarios that have no hardware in them, run against the real
// cycle with fakes behind the drivers. Idle current, the rail switch and USB
// are bench checks.

static const Ticks INTERVAL = UNIT_CONFIG.interval_s * SCHEDULE_TICKS_PER_SECOND;
static const Ticks OFFSET   = SCHEDULE_TRANSMIT_OFFSET;

void setUp() {
    fakesReset();
}
void tearDown() {}

// What setup() does once the drivers are up.
static void boot(uint8_t reset_reason = PACKET_RESET_POWER_ON) {
    cycleBegin(reset_reason);
    watchdogStart(UNIT_CONFIG.interval_s);
    scheduleStart(UNIT_CONFIG.interval_s);
}

// The packet the radio was last handed, decoded.
static Packet sentPacket() {
    Packet packet = {};
    TEST_ASSERT_TRUE(packetDecode(fake_radio.payload, fake_radio.len, &packet));
    return packet;
}

// --- The fake clock ----------------------------------------------------------
//
// Everything below rests on it, so it is checked first: a wait moves the clock
// to its target, a wait whose target has passed leaves it alone, and the
// deadlines step by exactly one interval from D(0), across the wrap too.

static void test_clock_waits_move_it_to_their_target_unless_passed() {
    fakeClockSet(1000);
    scheduleStart(UNIT_CONFIG.interval_s);

    TEST_ASSERT_EQUAL_UINT32(1000, scheduleWaitDeadline());  // D(0), at once
    TEST_ASSERT_EQUAL_UINT32(1000, scheduleNow());

    fakeClockAdvance(10);
    TEST_ASSERT_FALSE(scheduleWaitTransmit(1000));
    TEST_ASSERT_EQUAL_UINT32(1000 + OFFSET, scheduleNow());

    TEST_ASSERT_EQUAL_UINT32(1000 + INTERVAL, scheduleWaitDeadline());
    TEST_ASSERT_EQUAL_UINT32(1000 + INTERVAL, scheduleNow());

    fakeClockAdvance(OFFSET + 5);
    TEST_ASSERT_TRUE(scheduleWaitTransmit(1000 + INTERVAL));
    TEST_ASSERT_EQUAL_UINT32(1000 + INTERVAL + OFFSET + 5, scheduleNow());
}

static void test_clock_deadlines_step_by_one_interval_across_the_wrap() {
    fakeClockSet(0xFFFFFF00);
    scheduleStart(UNIT_CONFIG.interval_s);

    const Ticks d0 = scheduleWaitDeadline();
    const Ticks d1 = scheduleWaitDeadline();
    TEST_ASSERT_EQUAL_UINT32(0xFFFFFF00, d0);
    TEST_ASSERT_EQUAL_UINT32(INTERVAL, (Ticks)(d1 - d0));
    TEST_ASSERT_EQUAL_UINT32(INTERVAL - 0x100, d1);  // wrapped past zero
    TEST_ASSERT_EQUAL_UINT32(d1, scheduleNow());
}

// --- Absolute wake deadlines -------------------------------------------------

static void test_deadlines_stay_one_interval_apart_however_long_the_work() {
    fakeClockSet(5000);
    boot();

    const Ticks durations[] = {10, 40, 2, 63};
    for (uint32_t n = 0; n < 4; n++) {
        fake_sensor.duration = durations[n];
        const CycleReport report = cycleRun();
        TEST_ASSERT_EQUAL_UINT32(5000 + n * INTERVAL, report.deadline);
        TEST_ASSERT_EQUAL_UINT32(durations[n], report.measure_ticks);
        TEST_ASSERT_EQUAL_UINT32(report.deadline + OFFSET, fake_radio.sent_at);
        TEST_ASSERT_FALSE(report.overrun);
    }
}

static void test_deadlines_stay_one_interval_apart_across_the_tick_wrap() {
    fakeClockSet(0xFFFFFF00);
    boot();
    fake_sensor.duration = 30;

    const CycleReport first  = cycleRun();
    const CycleReport second = cycleRun();
    TEST_ASSERT_EQUAL_UINT32(0xFFFFFF00, first.deadline);
    TEST_ASSERT_EQUAL_UINT32(INTERVAL, (Ticks)(second.deadline - first.deadline));
    TEST_ASSERT_EQUAL_UINT32(second.deadline + OFFSET, fake_radio.sent_at);
}

// The wrap falls between the deadline and the transmit instant: the wait still
// ends at D + OFFSET, and a measurement that runs past it is still an overrun.
static void test_transmit_instant_and_overrun_hold_across_the_tick_wrap() {
    fakeClockSet(0xFFFFFFE0);
    boot();

    fake_sensor.duration = 0x10;
    CycleReport report = cycleRun();
    TEST_ASSERT_FALSE(report.overrun);
    TEST_ASSERT_EQUAL_UINT32(0x20, fake_radio.sent_at);  // 0xFFFFFFE0 + 64, wrapped

    fakesReset();
    fakeClockSet(0xFFFFFFE0);
    boot();
    fake_sensor.duration = 100;
    report = cycleRun();
    TEST_ASSERT_TRUE(report.overrun);
    TEST_ASSERT_EQUAL_UINT32(0x44, fake_radio.sent_at);  // as soon as ready
}

// --- Transmission at a fixed offset after the deadline -----------------------

static void test_a_slow_measurement_still_transmits_at_the_offset() {
    boot();
    fake_sensor.duration = OFFSET - 4;
    fake_pack.duration   = 3;

    const CycleReport report = cycleRun();
    TEST_ASSERT_EQUAL_UINT32(OFFSET - 1, report.measure_ticks);
    TEST_ASSERT_FALSE(report.overrun);
    TEST_ASSERT_EQUAL_UINT32(report.deadline + OFFSET, fake_radio.sent_at);
    TEST_ASSERT_EQUAL_UINT32(fake_radio.sent_at, report.sent_at);
}

static void test_an_overrun_sends_at_once_reports_it_and_keeps_the_next_deadline() {
    boot();
    fake_sensor.duration = OFFSET + 36;

    const CycleReport late = cycleRun();
    TEST_ASSERT_TRUE(late.overrun);
    TEST_ASSERT_EQUAL_UINT32(OFFSET + 36, late.measure_ticks);
    TEST_ASSERT_EQUAL_UINT32(late.deadline + OFFSET + 36, fake_radio.sent_at);
    TEST_ASSERT_EQUAL(CC1101_SEND_OK, late.radio);

    fake_sensor.duration = 20;
    const CycleReport next = cycleRun();
    TEST_ASSERT_FALSE(next.overrun);
    TEST_ASSERT_EQUAL_UINT32(late.deadline + INTERVAL, next.deadline);
    TEST_ASSERT_EQUAL_UINT32(next.deadline + OFFSET, fake_radio.sent_at);
}

// Boot ends when the first cycle starts, not when setup() returns: the core
// prints its banner in between, and that must not eat into the first offset.
static void test_the_first_packet_leaves_one_offset_after_boot() {
    fakeClockSet(777);
    boot();
    fakeClockAdvance(20);  // the core's banner, after setup()

    const CycleReport report = cycleRun();
    TEST_ASSERT_EQUAL_UINT32(797, report.deadline);
    TEST_ASSERT_EQUAL_UINT32(797 + OFFSET, fake_radio.sent_at);
    TEST_ASSERT_EQUAL_UINT32(1, fake_radio.sends);
    TEST_ASSERT_EQUAL_UINT32(0, sentPacket().sequence);
}

// --- Every cycle transmits while the radio is present ------------------------

static void test_no_sensor_at_boot_leaves_its_values_out_and_still_transmits() {
    fake_sensor.present = false;
    boot();

    for (uint32_t n = 0; n < 2; n++) {
        const CycleReport report = cycleRun();
        TEST_ASSERT_FALSE(report.sensor_measured);
        TEST_ASSERT_EQUAL_UINT32(report.deadline + OFFSET, fake_radio.sent_at);
        TEST_ASSERT_EQUAL_HEX8(PACKET_HAS_PACK_VOLTAGE, sentPacket().mask);
    }
    TEST_ASSERT_EQUAL_UINT32(0, fake_sensor.measures);  // never waited on
    TEST_ASSERT_EQUAL_UINT32(2, fake_radio.sends);
    TEST_ASSERT_EQUAL_STRING("DPTSFDPTSF", fake_log.c_str());
}

static void test_a_sensor_failing_in_one_cycle_leaves_only_that_packet_without_it() {
    boot();

    fake_sensor.result = SHT45_RESULT_BAD_CRC;
    const CycleReport failed = cycleRun();
    TEST_ASSERT_TRUE(failed.sensor_measured);
    TEST_ASSERT_EQUAL(SHT45_RESULT_BAD_CRC, failed.sensor);
    TEST_ASSERT_EQUAL_UINT32(failed.deadline + OFFSET, fake_radio.sent_at);
    TEST_ASSERT_EQUAL_HEX8(PACKET_HAS_PACK_VOLTAGE, sentPacket().mask);

    fake_sensor.result = SHT45_RESULT_NO_ANSWER;
    cycleRun();
    TEST_ASSERT_EQUAL_HEX8(PACKET_HAS_PACK_VOLTAGE, sentPacket().mask);

    fake_sensor.result = SHT45_RESULT_OK;
    cycleRun();
    TEST_ASSERT_EQUAL_HEX8(PACKET_KNOWN_MASK, sentPacket().mask);
    TEST_ASSERT_EQUAL_UINT32(3, fake_radio.sends);
}

static void test_no_radio_at_boot_attempts_nothing_but_keeps_schedule_and_watchdog() {
    fake_radio.present = false;
    fakeClockSet(100);
    boot();

    for (uint32_t n = 0; n < 3; n++) {
        const CycleReport report = cycleRun();
        TEST_ASSERT_EQUAL(CC1101_SEND_NO_RADIO, report.radio);
        TEST_ASSERT_EQUAL_UINT32(100 + n * INTERVAL, report.deadline);
    }
    TEST_ASSERT_EQUAL_UINT32(0, fake_radio.sends);
    TEST_ASSERT_EQUAL_UINT32(3, fake_watchdog.feeds);
    TEST_ASSERT_EQUAL_STRING("DMPTFDMPTFDMPTF", fake_log.c_str());
}

// --- Values ------------------------------------------------------------------

static void test_readings_go_out_converted_with_the_boot_reset_reason() {
    fake_sensor.t_word  = 12230;  // -12.34 °C
    fake_sensor.rh_word = 56360;  // 101.50 %RH, unclamped
    fake_sensor.attempts = 2;
    boot(PACKET_RESET_WATCHDOG);

    for (uint32_t n = 0; n < 2; n++) {
        const CycleReport report = cycleRun();
        TEST_ASSERT_EQUAL_UINT8(2, report.sensor_attempts);

        const Packet packet = sentPacket();
        TEST_ASSERT_EQUAL_HEX8(PACKET_KNOWN_MASK, packet.mask);
        TEST_ASSERT_EQUAL_INT16(-1234, packet.temperature);
        TEST_ASSERT_EQUAL_INT16(10150, packet.humidity);
        TEST_ASSERT_EQUAL_UINT16(4300, packet.pack_mv);
        TEST_ASSERT_EQUAL_UINT8(PACKET_RESET_WATCHDOG, packet.reset_reason);
    }
}

static void test_pack_voltage_below_1000_mv_is_left_out() {
    boot();

    fake_pack.mv = 999;
    CycleReport report = cycleRun();
    TEST_ASSERT_EQUAL_UINT16(999, report.pack_mv);
    TEST_ASSERT_EQUAL_HEX8(PACKET_HAS_TEMPERATURE | PACKET_HAS_HUMIDITY, sentPacket().mask);

    fake_pack.mv = 1000;
    report = cycleRun();
    TEST_ASSERT_EQUAL_HEX8(PACKET_KNOWN_MASK, sentPacket().mask);
    TEST_ASSERT_EQUAL_UINT16(1000, sentPacket().pack_mv);

    fake_pack.mv = 0;
    report = cycleRun();
    TEST_ASSERT_EQUAL_HEX8(PACKET_HAS_TEMPERATURE | PACKET_HAS_HUMIDITY, sentPacket().mask);
}

// --- Sequence number ---------------------------------------------------------

static void test_the_sequence_counts_through_a_failed_send() {
    boot();

    for (uint32_t n = 0; n < 7; n++) {
        cycleRun();
        TEST_ASSERT_EQUAL_UINT32(n, sentPacket().sequence);
    }

    fake_radio.result = CC1101_SEND_NO_SYNC;
    const CycleReport failed = cycleRun();
    TEST_ASSERT_EQUAL(CC1101_SEND_NO_SYNC, failed.radio);
    TEST_ASSERT_EQUAL_UINT32(7, failed.packet.sequence);

    fake_radio.result = CC1101_SEND_OK;
    cycleRun();
    TEST_ASSERT_EQUAL_UINT32(8, sentPacket().sequence);
}

static void test_the_sequence_restarts_at_0_after_a_reboot() {
    boot();
    for (uint32_t n = 0; n < 5; n++) {
        cycleRun();
    }
    TEST_ASSERT_EQUAL_UINT32(4, sentPacket().sequence);

    boot();
    cycleRun();
    TEST_ASSERT_EQUAL_UINT32(0, sentPacket().sequence);
}

// --- Watchdog ----------------------------------------------------------------

static void test_the_watchdog_is_fed_after_every_send_whatever_it_returned() {
    boot();
    TEST_ASSERT_TRUE(fake_watchdog.started);
    TEST_ASSERT_EQUAL_UINT32(UNIT_CONFIG.interval_s, fake_watchdog.interval_s);

    fake_radio.duration = 6;
    const Cc1101SendResult results[] = {CC1101_SEND_OK, CC1101_SEND_NO_WAKE,
                                        CC1101_SEND_NO_END, CC1101_SEND_NOT_ASLEEP};
    for (uint32_t n = 0; n < 4; n++) {
        fake_radio.result = results[n];
        fake_log.clear();
        cycleRun();
        TEST_ASSERT_EQUAL_STRING("DMPTSF", fake_log.c_str());
        TEST_ASSERT_EQUAL_UINT32(n + 1, fake_watchdog.feeds);
        TEST_ASSERT_EQUAL_UINT32(fake_radio.sent_at + 6, fake_watchdog.fed_at);
    }
}

// --- One unit configuration --------------------------------------------------

static void test_every_unit_is_unit_0_on_the_shared_interval_at_0_dbm() {
    TEST_ASSERT_EQUAL_UINT8(0, UNIT_CONFIG.unit_id);
    TEST_ASSERT_EQUAL_UINT32(CYCLE_INTERVAL_S, UNIT_CONFIG.interval_s);
    TEST_ASSERT_EQUAL_HEX8(CC1101_PATABLE_0DBM, UNIT_CONFIG.patable0);

    boot();
    const CycleReport first  = cycleRun();
    TEST_ASSERT_EQUAL_UINT8(0, fake_radio.payload[1]);  // the unit ID byte on the air
    const CycleReport second = cycleRun();
    TEST_ASSERT_EQUAL_UINT32(CYCLE_INTERVAL_S * SCHEDULE_TICKS_PER_SECOND,
                             (Ticks)(second.deadline - first.deadline));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_clock_waits_move_it_to_their_target_unless_passed);
    RUN_TEST(test_clock_deadlines_step_by_one_interval_across_the_wrap);
    RUN_TEST(test_deadlines_stay_one_interval_apart_however_long_the_work);
    RUN_TEST(test_deadlines_stay_one_interval_apart_across_the_tick_wrap);
    RUN_TEST(test_transmit_instant_and_overrun_hold_across_the_tick_wrap);
    RUN_TEST(test_a_slow_measurement_still_transmits_at_the_offset);
    RUN_TEST(test_an_overrun_sends_at_once_reports_it_and_keeps_the_next_deadline);
    RUN_TEST(test_the_first_packet_leaves_one_offset_after_boot);
    RUN_TEST(test_no_sensor_at_boot_leaves_its_values_out_and_still_transmits);
    RUN_TEST(test_a_sensor_failing_in_one_cycle_leaves_only_that_packet_without_it);
    RUN_TEST(test_no_radio_at_boot_attempts_nothing_but_keeps_schedule_and_watchdog);
    RUN_TEST(test_readings_go_out_converted_with_the_boot_reset_reason);
    RUN_TEST(test_pack_voltage_below_1000_mv_is_left_out);
    RUN_TEST(test_the_sequence_counts_through_a_failed_send);
    RUN_TEST(test_the_sequence_restarts_at_0_after_a_reboot);
    RUN_TEST(test_the_watchdog_is_fed_after_every_send_whatever_it_returned);
    RUN_TEST(test_every_unit_is_unit_0_on_the_shared_interval_at_0_dbm);
    return UNITY_END();
}
