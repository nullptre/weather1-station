#include <unity.h>

#include <vector>

#include "fakes.h"
#include "packet.h"
#include "receiver.h"
#include "tracker.h"
#include "units.h"

// The rx-cycle and rx-display scenarios that come down to one receiver step:
// which packets a listen accepts and to whom, when a listen ends, when the
// panel refreshes, the watchdog and the uptime. The real step runs against
// fakes: a scripted air, a panel that records each refresh, and one clock.
// The intervals come from the unit table, so the tests pass at the bench's
// 30 s and at 300 s alike.

static const Ticks S  = TICKS_PER_SECOND;
static const Ticks I0 = unitIntervalS(0) * S;
static const Ticks I1 = unitIntervalS(1) * S;
static const Ticks G  = TRACKER_GUARD;
static const Ticks B  = 1000;  // boot

static const uint8_t U0 = 1u << 0;
static const uint8_t U1 = 1u << 1;

static std::vector<ReceiverReport> reports;

void setUp() {
    fakesReset();
    reports.clear();
}
void tearDown() {}

static bool before(Ticks a, Ticks b) {
    return (int32_t)(a - b) < 0;
}

static Ticks intervalOf(uint8_t unit) {
    return unitIntervalS(unit) * S;
}

// What main.cpp does once the drivers are up.
static void boot(Ticks at = B, uint32_t period_s = RECEIVER_REFRESH_PERIOD_S) {
    fakeClockSet(at);
    watchdogStart(period_s);
    receiverBegin(period_s);
}

static Packet packetOf(uint8_t unit, uint32_t sequence, uint8_t reset = PACKET_RESET_POWER_ON) {
    Packet p       = {};
    p.unit_id      = unit;
    p.sequence     = sequence;
    p.reset_reason = reset;
    p.mask         = PACKET_KNOWN_MASK;
    p.temperature  = 1234;
    p.humidity     = 5650;
    p.pack_mv      = 4030;
    return p;
}

// Unit `unit` sends `count` packets one interval apart, the first at `first`.
static void transmits(uint8_t unit, Ticks first, uint32_t count, uint32_t sequence = 0) {
    for (uint32_t n = 0; n < count; n++) {
        fakeAirPacket(first + n * intervalOf(unit), packetOf(unit, sequence + n));
    }
}

static const ReceiverReport &step() {
    reports.push_back(receiverStep());
    return reports.back();
}

static void runUntil(Ticks t) {
    for (uint32_t steps = 0; before(clockNow(), t); steps++) {
        TEST_ASSERT_TRUE_MESSAGE(steps < 100000, "the receiver stopped moving the clock");
        step();
    }
}

// Step until the listen that starts at `start` has run, and no further.
static const ReceiverReport &runListenAt(Ticks start) {
    for (uint32_t steps = 0;; steps++) {
        TEST_ASSERT_TRUE_MESSAGE(steps < 100000, "no listen started there");
        const ReceiverReport &r = step();
        if (!r.refreshed && r.listen.start == start) {
            return r;
        }
    }
}

// Step until the panel refreshes once more, and return that refresh.
static FakeRefresh nextRefresh() {
    const size_t seen = fake_display.refreshes.size();
    for (uint32_t steps = 0; fake_display.refreshes.size() == seen; steps++) {
        TEST_ASSERT_TRUE_MESSAGE(steps < 100000, "the panel never refreshed");
        step();
    }
    return fake_display.refreshes.back();
}

static const ReceiverReport *listenStartingAt(Ticks start) {
    for (const ReceiverReport &r : reports) {
        if (!r.refreshed && r.listen.start == start) {
            return &r;
        }
    }
    return nullptr;
}

// Boot, and hear unit 0 at a0 and unit 1 at a1 in the boot search, which then
// ends: both units tracked, nothing else on the air.
static void bootTracking(Ticks a0, Ticks a1) {
    boot();
    transmits(0, a0, 1);
    transmits(1, a1, 1);
    const ReceiverReport &search = step();
    TEST_ASSERT_EQUAL_HEX8(U0 | U1, search.listen.searches);
    TEST_ASSERT_EQUAL_HEX8(U0 | U1, search.heard);
}

// --- Accepted packets, and when a listen ends --------------------------------

static void test_a_crc_failure_early_in_a_window_keeps_it_open_for_the_units_packet() {
    bootTracking(3000, 10000);
    const Ticks p0 = 3000 + I0;
    const uint8_t junk[10] = {1, 0, 1, 0, 0, 0, 0, 7, 0, 0};
    fakeAirBytes(p0 - 50, junk, sizeof(junk), false);
    fakeAirPacket(p0 + 10, packetOf(0, 1));
    runUntil(p0 + G + 1);

    const ReceiverReport *w = listenStartingAt(p0 - G);
    TEST_ASSERT_NOT_NULL(w);
    TEST_ASSERT_EQUAL_HEX8(U0, w->listen.waits);
    TEST_ASSERT_EQUAL_UINT8(1, w->crc_failed);
    TEST_ASSERT_EQUAL_UINT8(1, w->arrival_count);
    TEST_ASSERT_EQUAL_UINT8(0, w->arrivals[0].arrival.unit);
    TEST_ASSERT_EQUAL_INT32(10, w->arrivals[0].arrival.residual);
    TEST_ASSERT_EQUAL_HEX8(U0, w->heard);
    TEST_ASSERT_EQUAL_HEX8(0, w->missed);
}

static void test_an_unknown_version_and_an_unbuilt_unit_are_discarded_unheard() {
    bootTracking(3000, 10000);
    const Ticks p0 = 3000 + I0;

    uint8_t v2[PACKET_MAX_LEN];
    const Packet same = packetOf(0, 1);
    const size_t len = packetEncode(&same, v2, sizeof(v2));
    v2[0] = PACKET_VERSION + 1;
    fakeAirBytes(p0 - 60, v2, (uint8_t)len, true);
    fakeAirPacket(p0 - 40, packetOf(2, 5));  // the indoor unit's row, not built
    fakeAirPacket(p0 - 20, packetOf(7, 5));  // no row at all
    fakeAirPacket(p0 + 3, packetOf(0, 1));
    runUntil(p0 + G + 1);

    const ReceiverReport *w = listenStartingAt(p0 - G);
    TEST_ASSERT_NOT_NULL(w);
    TEST_ASSERT_EQUAL_UINT8(1, w->undecodable);
    TEST_ASSERT_EQUAL_UINT8(2, w->not_built);
    TEST_ASSERT_EQUAL_UINT8(1, w->arrival_count);
    TEST_ASSERT_EQUAL_UINT32(p0 + 3, trackerUnit(0).arrival);
    TEST_ASSERT_EQUAL_UINT32(10000, trackerUnit(1).arrival);
    TEST_ASSERT_FALSE(trackerUnit(2).heard);
}

static void test_a_units_packet_in_another_units_window_is_credited_to_it() {
    bootTracking(3000, 10000);
    const Ticks p1 = 10000 + I1;
    fakeAirPacket(p1 - 50, packetOf(0, 7));
    fakeAirPacket(p1 + 20, packetOf(1, 1));

    const ReceiverReport *w = &runListenAt(p1 - G);
    TEST_ASSERT_EQUAL_HEX8(U1, w->listen.waits);
    TEST_ASSERT_EQUAL_UINT8(2, w->arrival_count);
    TEST_ASSERT_EQUAL_UINT8(0, w->arrivals[0].arrival.unit);
    TEST_ASSERT_FALSE(w->arrivals[0].arrival.in_window);
    TEST_ASSERT_EQUAL_UINT8(1, w->arrivals[1].arrival.unit);  // still open after unit 0's
    TEST_ASSERT_EQUAL_INT32(20, w->arrivals[1].arrival.residual);
    TEST_ASSERT_EQUAL_HEX8(U0 | U1, w->heard);

    TEST_ASSERT_EQUAL_UINT32(p1 - 50, trackerUnit(0).arrival);  // re-anchored
    TEST_ASSERT_EQUAL_UINT8(0, trackerUnit(0).misses);
}

static void test_a_crossing_accepts_both_packets_in_one_merged_listen() {
    const Ticks a0 = 5000;
    const Ticks a1 = a0 - (I1 - I0) + 31;  // its next packet 31 ticks after unit 0's
    bootTracking(a0, a1);
    const Ticks p0 = a0 + I0;
    const Ticks p1 = a1 + I1;
    TEST_ASSERT_EQUAL_UINT32(p0 + 31, p1);

    fakeAirPacket(p0 + 2, packetOf(0, 1));
    fakeAirPacket(p1 - 1, packetOf(1, 1));
    runUntil(p1 + G + 1);

    const ReceiverReport *w = listenStartingAt(p0 - G);
    TEST_ASSERT_NOT_NULL(w);
    TEST_ASSERT_EQUAL_HEX8(U0 | U1, w->listen.waits);
    TEST_ASSERT_EQUAL_HEX8(U0 | U1, w->heard);
    TEST_ASSERT_EQUAL_UINT8(2, w->arrival_count);
    TEST_ASSERT_EQUAL_INT32(2, w->arrivals[0].arrival.residual);
    TEST_ASSERT_EQUAL_INT32(-1, w->arrivals[1].arrival.residual);
    TEST_ASSERT_EQUAL_HEX8(0, w->missed);
}

// --- Arrival time, residual, reboot ------------------------------------------

static void test_the_arrival_is_the_sync_tick_however_long_the_read_out() {
    bootTracking(3000, 10000);
    fake_radio.readout_ticks = 400;
    const Ticks p0 = 3000 + I0;
    fakeAirPacket(p0 + 5, packetOf(0, 1));
    runUntil(p0 + G + 1);

    const ReceiverReport *w = listenStartingAt(p0 - G);
    TEST_ASSERT_NOT_NULL(w);
    TEST_ASSERT_TRUE(w->ended - (p0 + 5) >= 400);
    TEST_ASSERT_EQUAL_UINT32(p0 + 5, w->arrivals[0].tick);
    TEST_ASSERT_EQUAL_INT32(5, w->arrivals[0].arrival.residual);
    TEST_ASSERT_EQUAL_UINT32(p0 + 5, trackerUnit(0).arrival);
}

static void test_a_packet_7_ticks_late_reports_a_residual_of_plus_7() {
    bootTracking(3000, 10000);
    const Ticks p0 = 3000 + I0;
    fakeAirPacket(p0 + 7, packetOf(0, 1));
    runUntil(p0 + G + 1);

    const ReceiverReport *w = listenStartingAt(p0 - G);
    TEST_ASSERT_NOT_NULL(w);
    TEST_ASSERT_TRUE(w->arrivals[0].arrival.in_window);
    TEST_ASSERT_EQUAL_INT32(7, w->arrivals[0].arrival.residual);
}

static void test_a_sequence_drop_is_reported_as_a_reboot_with_its_reset_reason() {
    boot();
    transmits(0, 3000, 1, 4021);
    transmits(1, 10000, 1);
    step();
    const Ticks p0 = 3000 + I0;
    fakeAirPacket(p0 + 4, packetOf(0, 0, PACKET_RESET_PIN));
    runUntil(p0 + G + 1);

    const ReceiverReport *w = listenStartingAt(p0 - G);
    TEST_ASSERT_NOT_NULL(w);
    TEST_ASSERT_TRUE(w->arrivals[0].arrival.rebooted);
    TEST_ASSERT_EQUAL_UINT32(0, w->arrivals[0].packet.sequence);
    TEST_ASSERT_EQUAL_UINT8(PACKET_RESET_PIN, w->arrivals[0].packet.reset_reason);
}

// --- A refresh waits for a gap -------------------------------------------------

static void test_a_refresh_due_2_s_before_a_window_starts_after_it() {
    boot();
    const Ticks R            = B + RECEIVER_REFRESH_PERIOD_S * S;
    const Ticks window_start = R + 2 * S;
    const Ticks p0           = window_start + G;
    const uint32_t back      = (p0 - B) / I0;  // whole intervals back into the boot search
    transmits(0, p0 - back * I0, back + 3);
    runUntil(window_start + 10 * S);

    const ReceiverReport *w = listenStartingAt(window_start);
    TEST_ASSERT_NOT_NULL(w);
    TEST_ASSERT_EQUAL_HEX8(U0, w->heard);
    TEST_ASSERT_EQUAL_UINT32(1, fake_display.refreshes.size());
    TEST_ASSERT_EQUAL_UINT32(w->ended, fake_display.refreshes[0].start);
}

// A refresh period shorter than any real one, to put the first refresh inside
// the boot search; the rule under test does not depend on the period.
static void test_a_refresh_due_during_a_search_starts_after_it() {
    boot(B, unitIntervalS(1) / 2);
    transmits(0, B + 10 * S, 3);  // unit 1 is silent, so the search runs its full length
    const ReceiverReport &search = step();
    TEST_ASSERT_EQUAL_HEX8(U0 | U1, search.listen.searches);
    TEST_ASSERT_EQUAL_UINT32(B + I1 + 2 * G, search.ended);
    TEST_ASSERT_TRUE(fake_display.refreshes.empty());

    const Ticks ended = search.ended;
    TEST_ASSERT_TRUE(step().refreshed);
    TEST_ASSERT_EQUAL_UINT32(ended, fake_display.refreshes[0].start);
}

// The same, with a window opening 2 s after the search: the refresh, overdue by
// then, still waits for the gap after that window.
static void test_an_overdue_refresh_still_waits_for_a_gap() {
    boot(B, unitIntervalS(1) / 2);
    const Ticks search_end = B + I1 + 2 * G;
    transmits(0, search_end + 2 * S + G - I0, 3);
    step();

    const ReceiverReport &w = step();
    TEST_ASSERT_FALSE(w.refreshed);
    TEST_ASSERT_EQUAL_UINT32(search_end + 2 * S, w.listen.start);
    TEST_ASSERT_EQUAL_HEX8(U0, w.heard);

    const Ticks ended = w.ended;
    TEST_ASSERT_TRUE(step().refreshed);
    TEST_ASSERT_EQUAL_UINT32(ended, fake_display.refreshes[0].start);
}

// --- One refresh per refresh period --------------------------------------------

// Both units on the air throughout: refreshes one period apart, from the end of
// one to the start of the next, give or take the wait for a gap; the first
// a full period after boot; and every packet heard.
static void checkRefreshesEvery(uint32_t period_s) {
    const Ticks run = 40 * 60 * S;
    boot(B, period_s);
    // Off a whole second by 31 ticks, so that where the units cross, unit 1's
    // packet follows unit 0's rather than colliding with it.
    transmits(0, B + 5 * S, run / I0 + 2);
    transmits(1, B + 20 * S + 31, run / I1 + 2);
    runUntil(B + run);

    const std::vector<FakeRefresh> &r = fake_display.refreshes;
    TEST_ASSERT_TRUE(r.size() >= 5);
    TEST_ASSERT_TRUE(r[0].start - B >= period_s * S);
    // At most two windows, one per unit, can each hold a refresh back by a
    // gap and their own length.
    const Ticks wait = 3 * RECEIVER_REFRESH_GAP;
    TEST_ASSERT_TRUE(r[0].start - B < period_s * S + wait);
    for (size_t n = 1; n < r.size(); n++) {
        const Ticks apart = r[n].start - r[n - 1].end;
        TEST_ASSERT_TRUE(apart >= period_s * S);
        TEST_ASSERT_TRUE(apart < period_s * S + wait);
    }

    // Nothing missed, and every packet sent before the last refresh heard.
    const FakeRefresh &last = r.back();
    uint32_t sent = 0;
    for (const FakeAirPacket &p : fake_radio.air) {
        sent += before(p.sync_tick, last.start) ? 1 : 0;
    }
    TEST_ASSERT_EQUAL_UINT32(0, last.input.missed);
    TEST_ASSERT_EQUAL_UINT32(sent, last.input.heard);
}

static void test_refreshes_once_per_refresh_period() {
    checkRefreshesEvery(RECEIVER_REFRESH_PERIOD_S);
}

static void test_a_missed_window_shows_at_the_next_refresh() {
    bootTracking(3000, 10000);
    const Ticks until = B + RECEIVER_REFRESH_PERIOD_S * S + 20 * S;
    transmits(0, 3000 + 2 * I0, until / I0 + 2, 2);  // packet 1 is lost
    transmits(1, 10000 + I1, until / I1 + 2, 1);
    runUntil(until);

    TEST_ASSERT_TRUE(fake_display.refreshes.size() >= 1);
    TEST_ASSERT_EQUAL_UINT32(1, fake_display.refreshes[0].input.missed);
}

static void test_refreshes_continue_through_24_h_with_nothing_heard() {
    const uint32_t period_s = RECEIVER_REFRESH_PERIOD_S;
    boot();
    runUntil(B + 24 * 3600 * S);

    const std::vector<FakeRefresh> &r = fake_display.refreshes;
    const Ticks longest = period_s * S + RECEIVER_REFRESH_GAP + I1 + 2 * G;
    TEST_ASSERT_TRUE(r.size() >= 24 * 3600 * S / (longest + fake_display.duration));
    for (size_t n = 1; n < r.size(); n++) {
        TEST_ASSERT_TRUE(r[n].start - r[n - 1].end <= longest);
        TEST_ASSERT_FALSE(r[n].input.units[0].heard);
        TEST_ASSERT_FALSE(r[n].input.units[1].heard);
    }
}

// --- Which units the panel shows as not tracked ----------------------------------

static void test_a_unit_the_boot_search_did_not_find_is_searching_and_unheard() {
    boot();
    transmits(0, B + 5 * S, RECEIVER_REFRESH_PERIOD_S * S / I0 + 4);
    const FakeRefresh r = nextRefresh();
    TEST_ASSERT_TRUE(r.input.units[1].searching);
    TEST_ASSERT_FALSE(r.input.units[1].heard);
    TEST_ASSERT_FALSE(r.input.units[0].searching);
    TEST_ASSERT_TRUE(r.input.units[0].heard);
}

// Unit 1 is heard in the boot search, then misses three windows, and the search
// they start fails.
static void test_a_unit_lost_after_a_failed_search_is_searching_with_its_last_packet() {
    const Ticks a1 = B + 10 * S;
    boot();
    transmits(0, B + 5 * S, (4 * I1 + RECEIVER_REFRESH_PERIOD_S * S) / I0 + 4);
    transmits(1, a1, 1, 41);
    uint8_t misses = 0;
    for (uint32_t steps = 0; trackerUnit(1).state != UNIT_LOST; steps++) {
        TEST_ASSERT_TRUE_MESSAGE(steps < 100000, "unit 1's search never failed");
        const ReceiverReport &r = step();
        misses += ((r.missed | r.passed) & U1) ? 1 : 0;
    }
    TEST_ASSERT_EQUAL_UINT8(3, misses);

    const FakeRefresh r = nextRefresh();
    TEST_ASSERT_TRUE(r.input.units[1].searching);
    TEST_ASSERT_TRUE(r.input.units[1].heard);
    TEST_ASSERT_EQUAL_UINT32(41, r.input.units[1].packet.sequence);
    TEST_ASSERT_EQUAL_UINT32((r.start - a1) / S, r.input.units[1].age_s);
    TEST_ASSERT_FALSE(r.input.units[0].searching);
}

// Unit 1 is heard in the boot search and once more, then falls silent. The
// refresh period puts the first refresh about 10 s before its third empty
// window would open.
static void test_a_tracked_unit_that_missed_two_windows_is_not_searching() {
    const Ticks a1    = B + 10 * S;
    const Ticks third = a1 + I1 + 3 * I1 - 3 * G;
    boot(B, (third - 10 * S - B) / S);
    transmits(1, a1, 2);
    const FakeRefresh r = nextRefresh();
    TEST_ASSERT_EQUAL(UNIT_TRACKING, trackerUnit(1).state);
    TEST_ASSERT_EQUAL_UINT8(2, trackerUnit(1).misses);
    TEST_ASSERT_FALSE(r.input.units[1].searching);
}

// Nothing on the air at boot, so both units wait out 1 h; unit 1 starts
// transmitting just after its search opens.
static void test_a_unit_found_again_before_the_refresh_is_not_searching() {
    boot();
    TEST_ASSERT_EQUAL_HEX8(0, step().heard);
    const Ticks due = trackerUnit(1).search_due;
    transmits(1, due + 5 * S, RECEIVER_REFRESH_PERIOD_S * S / I1 + 4);

    const ReceiverReport &search = runListenAt(due);
    TEST_ASSERT_EQUAL_HEX8(U0 | U1, search.listen.searches);
    TEST_ASSERT_EQUAL_HEX8(U1, search.heard);
    TEST_ASSERT_TRUE(fake_display.refreshes.back().input.units[1].searching);

    const FakeRefresh r = nextRefresh();
    TEST_ASSERT_FALSE(r.input.units[1].searching);
    TEST_ASSERT_TRUE(r.input.units[0].searching);
}

// --- The red LED through a search ----------------------------------------------

struct RedCall {
    Ticks tick;
    bool  lit;
};

// The fake LED's calls from `first` on are exactly `expected`, each the red
// alone or nothing.
static void assertRedCalls(size_t first, const std::vector<RedCall> &expected) {
    TEST_ASSERT_EQUAL_size_t(first + expected.size(), fake_led.calls.size());
    for (size_t i = 0; i < expected.size(); i++) {
        const FakeLedCall &call = fake_led.calls[first + i];
        TEST_ASSERT_EQUAL_UINT32(expected[i].tick, call.tick);
        TEST_ASSERT_EQUAL(expected[i].lit, call.red);
        TEST_ASSERT_FALSE(call.green);
        TEST_ASSERT_FALSE(call.blue);
    }
}

// Unit 0's packet lands between flashes, so the radio returns once without
// changing them; unit 1 is silent, so the search runs its full length.
static void test_a_search_flashes_the_red_led_every_2_s_from_its_start() {
    boot();
    transmits(0, B + 1000, 1);
    const ReceiverReport &search = step();
    TEST_ASSERT_EQUAL_HEX8(U0 | U1, search.listen.searches);
    TEST_ASSERT_EQUAL_HEX8(U0, search.heard);
    TEST_ASSERT_EQUAL_UINT32(B + I1 + 2 * G, search.ended);

    std::vector<RedCall> expected;
    for (Ticks t = B; before(t, search.ended); t += RECEIVER_FLASH_PERIOD) {
        const Ticks off = t + RECEIVER_FLASH_LIT;
        expected.push_back({t, true});
        expected.push_back({before(off, search.ended) ? off : search.ended, false});
    }
    assertRedCalls(0, expected);
}

static void test_the_red_led_is_off_when_the_searched_unit_is_heard_during_a_flash() {
    boot();
    const Ticks flash = B + 2 * RECEIVER_FLASH_PERIOD;
    transmits(0, B + 1000, 1);
    transmits(1, flash + 20, 1);
    const ReceiverReport &search = step();
    TEST_ASSERT_EQUAL_HEX8(U0 | U1, search.heard);
    TEST_ASSERT_TRUE(before(search.ended, flash + RECEIVER_FLASH_LIT));

    const size_t n = fake_led.calls.size();
    assertRedCalls(n - 2, {{flash, true}, {search.ended, false}});
}

// Unit 0's packet lands 10 ticks into the second flash, and the search goes on
// for unit 1.
static void test_a_packet_during_a_flash_is_received_and_the_flash_resumes() {
    boot();
    const Ticks flash = B + RECEIVER_FLASH_PERIOD;
    transmits(0, flash + 10, 1);
    const ReceiverReport &search = step();
    TEST_ASSERT_EQUAL_UINT8(1, search.arrival_count);
    TEST_ASSERT_EQUAL_UINT32(flash + 10, search.arrivals[0].tick);

    // Off when the radio returns, then lit again by the next call, the flash
    // still due, until it ends; then the next one.
    const Ticks back = flash + 10 + fake_radio.air_ticks + fake_radio.readout_ticks;
    TEST_ASSERT_TRUE(before(back, flash + RECEIVER_FLASH_LIT));
    const std::vector<RedCall> expected = {
        {flash, true},
        {back, false},
        {back, true},
        {flash + RECEIVER_FLASH_LIT, false},
        {flash + RECEIVER_FLASH_PERIOD, true},
    };
    TEST_ASSERT_TRUE(fake_led.calls.size() >= 2 + expected.size());
    for (size_t i = 0; i < expected.size(); i++) {
        TEST_ASSERT_EQUAL_UINT32(expected[i].tick, fake_led.calls[2 + i].tick);
        TEST_ASSERT_EQUAL(expected[i].lit, fake_led.calls[2 + i].red);
    }
    TEST_ASSERT_FALSE(fake_led.calls.back().red);
}

static void test_a_window_with_no_search_never_lights_the_red_led() {
    bootTracking(3000, 10000);
    fake_led.calls.clear();
    transmits(0, 3000 + I0, 5, 1);
    transmits(1, 10000 + I1, 5, 1);
    runUntil(10000 + 5 * I1 + 5 * G);

    uint32_t windows = 0;
    for (size_t i = 1; i < reports.size(); i++) {
        if (!reports[i].refreshed) {
            TEST_ASSERT_EQUAL_HEX8(0, reports[i].listen.searches);
            windows++;
        }
    }
    TEST_ASSERT_TRUE(windows >= 10);  // five of each unit's, all heard
    TEST_ASSERT_EQUAL_size_t(0, fake_led.calls.size());
}

// --- The watchdog --------------------------------------------------------------

// Searches run their full length and every refresh runs to the panel's 20 s
// timeout, and still the watchdog is fed within two refresh periods.
static void test_the_watchdog_is_fed_within_two_refresh_periods() {
    const uint32_t period_s = RECEIVER_REFRESH_PERIOD_S;
    fake_display.duration = 20 * S;
    boot();
    runUntil(B + 6 * 3600 * S);

    TEST_ASSERT_TRUE(fake_watchdog.started);
    TEST_ASSERT_EQUAL_UINT32(period_s, fake_watchdog.period_s);
    TEST_ASSERT_TRUE(fake_watchdog.longest_unfed >= I1 + 2 * G);  // a full search, unfed
    TEST_ASSERT_TRUE(fake_watchdog.longest_unfed <= 2 * period_s * S);
}

// --- Uptime --------------------------------------------------------------------

static void test_the_uptime_keeps_counting_across_the_tick_wrap() {
    const Ticks boot_at = 0xFFFFFFFF - 60 * S;  // a minute before the wrap
    boot(boot_at);
    runUntil(boot_at + 20 * 60 * S);

    TEST_ASSERT_TRUE(fake_display.refreshes.size() >= 3);
    for (const FakeRefresh &r : fake_display.refreshes) {
        TEST_ASSERT_EQUAL_UINT64((Ticks)(r.start - boot_at) / S, r.input.uptime_s);
    }
    TEST_ASSERT_EQUAL_UINT64((Ticks)(clockNow() - boot_at), receiverUptimeTicks());
    TEST_ASSERT_TRUE(clockNow() < boot_at);  // wrapped
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_a_crc_failure_early_in_a_window_keeps_it_open_for_the_units_packet);
    RUN_TEST(test_an_unknown_version_and_an_unbuilt_unit_are_discarded_unheard);
    RUN_TEST(test_a_units_packet_in_another_units_window_is_credited_to_it);
    RUN_TEST(test_a_crossing_accepts_both_packets_in_one_merged_listen);
    RUN_TEST(test_the_arrival_is_the_sync_tick_however_long_the_read_out);
    RUN_TEST(test_a_packet_7_ticks_late_reports_a_residual_of_plus_7);
    RUN_TEST(test_a_sequence_drop_is_reported_as_a_reboot_with_its_reset_reason);
    RUN_TEST(test_a_refresh_due_2_s_before_a_window_starts_after_it);
    RUN_TEST(test_a_refresh_due_during_a_search_starts_after_it);
    RUN_TEST(test_an_overdue_refresh_still_waits_for_a_gap);
    RUN_TEST(test_refreshes_once_per_refresh_period);
    RUN_TEST(test_a_missed_window_shows_at_the_next_refresh);
    RUN_TEST(test_refreshes_continue_through_24_h_with_nothing_heard);
    RUN_TEST(test_a_unit_the_boot_search_did_not_find_is_searching_and_unheard);
    RUN_TEST(test_a_unit_lost_after_a_failed_search_is_searching_with_its_last_packet);
    RUN_TEST(test_a_tracked_unit_that_missed_two_windows_is_not_searching);
    RUN_TEST(test_a_unit_found_again_before_the_refresh_is_not_searching);
    RUN_TEST(test_a_search_flashes_the_red_led_every_2_s_from_its_start);
    RUN_TEST(test_the_red_led_is_off_when_the_searched_unit_is_heard_during_a_flash);
    RUN_TEST(test_a_packet_during_a_flash_is_received_and_the_flash_resumes);
    RUN_TEST(test_a_window_with_no_search_never_lights_the_red_led);
    RUN_TEST(test_the_watchdog_is_fed_within_two_refresh_periods);
    RUN_TEST(test_the_uptime_keeps_counting_across_the_tick_wrap);
    return UNITY_END();
}
