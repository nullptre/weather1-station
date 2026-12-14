#include <unity.h>

#include "clock.h"
#include "packet.h"
#include "tracker.h"
#include "units.h"

// The rx-cycle scenarios the tracker decides on its own: where each window
// falls, when a unit is searched for, how a failed search backs off, and how
// listens merge. The intervals come from the unit table, so the tests pass at
// the bench's 30 s and at 300 s alike.

static const Ticks I0 = unitIntervalS(0) * TICKS_PER_SECOND;
static const Ticks I1 = unitIntervalS(1) * TICKS_PER_SECOND;
static const Ticks G  = TRACKER_GUARD;
static const Ticks HOUR = 3600 * TICKS_PER_SECOND;

static const uint8_t U0 = 1u << 0;
static const uint8_t U1 = 1u << 1;

void setUp() {}
void tearDown() {}

static Packet packetFrom(uint8_t unit, uint32_t sequence) {
    Packet p   = {};
    p.unit_id  = unit;
    p.sequence = sequence;
    p.mask     = PACKET_HAS_TEMPERATURE | PACKET_HAS_HUMIDITY;
    return p;
}

static Arrival hear(uint8_t unit, Ticks at, uint32_t sequence = 0) {
    return trackerHeard(at, packetFrom(unit, sequence), -40);
}

// Boot at `boot`, hear unit 0 at a0 in the boot search, and let the search run
// out without unit 1, which then waits an hour. Returns the boot listen.
static Listen bootHearingOnlyUnit0(Ticks boot, Ticks a0) {
    trackerBegin(boot);
    const Listen search = trackerNextListen(boot);
    hear(0, a0);
    trackerListenEnded(search, U0, search.end);
    return search;
}

// Miss unit 0's next window, as the receiver would: listen to it, hear nothing.
static void missNextWindowOfUnit0() {
    const Listen w = trackerNextListen(trackerUnit(0).arrival);
    TEST_ASSERT_EQUAL_HEX8(U0, w.waits);
    trackerListenEnded(w, 0, w.end);
}

// --- Boot -----------------------------------------------------------------------

static void test_boot_searches_every_built_unit_and_never_an_unbuilt_one() {
    trackerBegin(5000);
    const Listen boot = trackerNextListen(5000);

    uint8_t built = 0;
    for (uint8_t u = 0; u < UNIT_COUNT; u++) {
        if (UNITS[u].built) {
            built |= (uint8_t)(1u << u);
        }
    }
    TEST_ASSERT_EQUAL_HEX8(built, boot.waits);
    TEST_ASSERT_EQUAL_HEX8(built, boot.searches);
    TEST_ASSERT_FALSE(UNITS[2].built);
    TEST_ASSERT_FALSE(boot.waits & (1u << 2));

    // One interval of the slowest built unit, plus two guards.
    TEST_ASSERT_EQUAL_UINT32(5000, boot.start);
    TEST_ASSERT_EQUAL_UINT32(5000 + I1 + 2 * G, boot.end);
}

// A search that falls due while the receiver was busy starts when it can, and
// still lasts its full length.
static void test_a_late_search_starts_now_and_keeps_its_length() {
    trackerBegin(5000);
    const Listen boot = trackerNextListen(5900);
    TEST_ASSERT_EQUAL_UINT32(5900, boot.start);
    TEST_ASSERT_EQUAL_UINT32(5900 + I1 + 2 * G, boot.end);
}

// --- A predicted window per tracked unit ---------------------------------------

static void test_the_first_window_after_an_arrival_is_one_interval_on_with_one_guard() {
    const Ticks a0 = 20000;
    const Listen boot = bootHearingOnlyUnit0(10000, a0);

    const UnitTrack &t1 = trackerUnit(1);
    TEST_ASSERT_EQUAL(UNIT_LOST, t1.state);
    TEST_ASSERT_EQUAL_UINT32(boot.end + HOUR, t1.search_due);

    const Listen w = trackerNextListen(boot.end);
    TEST_ASSERT_EQUAL_HEX8(U0, w.waits);
    TEST_ASSERT_EQUAL_HEX8(0, w.searches);
    TEST_ASSERT_EQUAL_UINT32(a0 + I0 - G, w.start);
    TEST_ASSERT_EQUAL_UINT32(a0 + I0 + G, w.end);
}

static void test_after_one_miss_the_window_is_two_intervals_on_with_two_guards() {
    const Ticks a0 = 20000;
    bootHearingOnlyUnit0(10000, a0);

    const Listen first = trackerNextListen(a0);
    TEST_ASSERT_EQUAL_HEX8(U0, trackerListenEnded(first, 0, first.end));
    TEST_ASSERT_EQUAL_UINT8(1, trackerUnit(0).misses);

    const Listen second = trackerNextListen(first.end);
    TEST_ASSERT_EQUAL_UINT32(a0 + 2 * I0 - 2 * G, second.start);
    TEST_ASSERT_EQUAL_UINT32(a0 + 2 * I0 + 2 * G, second.end);
}

static void test_an_arrival_reports_its_residual_against_the_prediction() {
    const Ticks a0 = 20000;
    bootHearingOnlyUnit0(10000, a0);

    const Arrival on_time = hear(0, a0 + I0 + 7, 1);
    TEST_ASSERT_EQUAL(UNIT_TRACKING, on_time.was);
    TEST_ASSERT_TRUE(on_time.in_window);
    TEST_ASSERT_EQUAL_INT32(7, on_time.residual);

    // After one miss the prediction is two intervals on from the last arrival.
    missNextWindowOfUnit0();
    const Arrival late = hear(0, a0 + I0 + 7 + 2 * I0 - 150, 3);
    TEST_ASSERT_TRUE(late.in_window);
    TEST_ASSERT_EQUAL_INT32(-150, late.residual);
}

// --- Missing, searching, backing off -------------------------------------------

static void test_the_third_miss_in_a_row_starts_a_search_of_one_interval_and_two_guards() {
    bootHearingOnlyUnit0(10000, 20000);

    missNextWindowOfUnit0();
    missNextWindowOfUnit0();
    TEST_ASSERT_EQUAL(UNIT_TRACKING, trackerUnit(0).state);

    const Listen third = trackerNextListen(trackerUnit(0).arrival);
    trackerListenEnded(third, 0, third.end);
    TEST_ASSERT_EQUAL(UNIT_SEARCHING, trackerUnit(0).state);

    const Listen search = trackerNextListen(third.end);
    TEST_ASSERT_EQUAL_HEX8(U0, search.waits);
    TEST_ASSERT_EQUAL_HEX8(U0, search.searches);
    TEST_ASSERT_EQUAL_UINT32(third.end, search.start);
    TEST_ASSERT_EQUAL_UINT32(third.end + I0 + 2 * G, search.end);
}

static void test_two_misses_then_a_packet_start_no_search_and_clear_the_count() {
    const Ticks a0 = 20000;
    bootHearingOnlyUnit0(10000, a0);

    missNextWindowOfUnit0();
    missNextWindowOfUnit0();
    const Listen third = trackerNextListen(a0);
    const Arrival a = hear(0, a0 + 3 * I0, 3);
    TEST_ASSERT_TRUE(a.in_window);
    TEST_ASSERT_EQUAL_UINT8(0, trackerListenEnded(third, U0, a0 + 3 * I0 + 10));

    TEST_ASSERT_EQUAL(UNIT_TRACKING, trackerUnit(0).state);
    TEST_ASSERT_EQUAL_UINT8(0, trackerUnit(0).misses);
    const Listen next = trackerNextListen(a0 + 3 * I0 + 10);
    TEST_ASSERT_EQUAL_HEX8(0, next.searches);
    TEST_ASSERT_EQUAL_UINT32(a0 + 4 * I0 - G, next.start);
}

static void test_a_failed_search_backs_off_1_h_4_h_24_h_24_h() {
    const Listen boot = bootHearingOnlyUnit0(10000, 20000);
    Ticks ended = boot.end;
    TEST_ASSERT_EQUAL_UINT32(ended + HOUR, trackerUnit(1).search_due);

    const Ticks waits[] = {4 * HOUR, 24 * HOUR, 24 * HOUR};
    for (uint8_t n = 0; n < 3; n++) {
        // Unit 0 is heard just before each search, so the search starts at
        // unit 1's due tick, with unit 0's next window folded into it.
        const Ticks due = trackerUnit(1).search_due;
        hear(0, due - 2 * G, 100 + n);
        const Listen search = trackerNextListen(due);
        TEST_ASSERT_EQUAL_UINT32(due, search.start);
        TEST_ASSERT_EQUAL_HEX8(U1, search.searches);

        trackerListenEnded(search, 0, search.end);
        TEST_ASSERT_EQUAL(UNIT_LOST, trackerUnit(1).state);
        TEST_ASSERT_EQUAL_UINT32(search.end + waits[n], trackerUnit(1).search_due);
    }
}

static void test_a_unit_heard_during_its_backoff_is_tracked_and_its_backoff_cleared() {
    bootHearingOnlyUnit0(10000, 20000);

    // Its second search fails too, so its next wait is 4 h.
    const Ticks due = trackerUnit(1).search_due;
    hear(0, due - 2 * G, 1);
    const Listen search = trackerNextListen(due);
    trackerListenEnded(search, 0, search.end);
    TEST_ASSERT_EQUAL_UINT8(2, trackerUnit(1).failed_searches);

    // Heard in unit 0's window, long before that.
    const Ticks a1 = search.end + 600;
    const Arrival a = hear(1, a1, 7);
    TEST_ASSERT_EQUAL(UNIT_LOST, a.was);
    TEST_ASSERT_FALSE(a.in_window);
    TEST_ASSERT_EQUAL(UNIT_TRACKING, trackerUnit(1).state);
    TEST_ASSERT_EQUAL_UINT8(0, trackerUnit(1).failed_searches);

    // Lost again, it waits 1 h, not 24 h.
    for (uint8_t n = 0; n < 3; n++) {
        hear(0, trackerUnit(1).arrival + (n + 1) * I1 - 5000, 10 + n);  // keep unit 0 away
        const Listen w = trackerNextListen(trackerUnit(1).arrival);
        TEST_ASSERT_EQUAL_HEX8(U1, w.waits & U1);
        trackerListenEnded(w, 0, w.end);
    }
    TEST_ASSERT_EQUAL(UNIT_SEARCHING, trackerUnit(1).state);
    const Listen again = trackerNextListen(trackerUnit(1).search_due);
    TEST_ASSERT_EQUAL_HEX8(U1, again.searches);
    trackerListenEnded(again, 0, again.end);
    TEST_ASSERT_EQUAL_UINT32(again.end + HOUR, trackerUnit(1).search_due);
}

// --- Merging --------------------------------------------------------------------

static void test_two_overlapping_windows_merge_into_one_listen_waiting_for_both() {
    trackerBegin(0);
    const Listen boot = trackerNextListen(0);
    // Unit 1 one interval of unit 0 less 30 ms later, so their next windows
    // overlap: unit 1's predicted tick is I1 - I0 + ~30 ms after unit 0's.
    const Ticks a0 = 5000;
    const Ticks a1 = a0 - (I1 - I0) + 31;
    hear(0, a0);
    hear(1, a1);
    trackerListenEnded(boot, U0 | U1, a0 + 100);

    const Listen merged = trackerNextListen(a0 + 100);
    TEST_ASSERT_EQUAL_HEX8(U0 | U1, merged.waits);
    TEST_ASSERT_EQUAL_HEX8(0, merged.searches);
    TEST_ASSERT_EQUAL_UINT32(a0 + I0 - G, merged.start);
    TEST_ASSERT_EQUAL_UINT32(a1 + I1 + G, merged.end);
}

static void test_windows_that_do_not_overlap_stay_separate() {
    trackerBegin(0);
    const Listen boot = trackerNextListen(0);
    const Ticks a0 = 5000;
    const Ticks a1 = a0 - (I1 - I0) + 2 * G + 1;  // unit 1's window opens just after unit 0's ends
    hear(0, a0);
    hear(1, a1);
    trackerListenEnded(boot, U0 | U1, a0 + 100);

    const Listen next = trackerNextListen(a0 + 100);
    TEST_ASSERT_EQUAL_HEX8(U0, next.waits);
    TEST_ASSERT_EQUAL_UINT32(a0 + I0 + G, next.end);
}

static void test_a_window_inside_a_search_is_folded_in() {
    bootHearingOnlyUnit0(10000, 20000);
    const Ticks due = trackerUnit(1).search_due;
    hear(0, due - I0 / 2, 9);  // unit 0's next window falls mid-search

    const Listen search = trackerNextListen(due);
    TEST_ASSERT_EQUAL_HEX8(U0 | U1, search.waits);
    TEST_ASSERT_EQUAL_HEX8(U1, search.searches);
    TEST_ASSERT_EQUAL_UINT32(due, search.start);
    TEST_ASSERT_EQUAL_UINT32(due + I1 + 2 * G, search.end);
}

// --- A window that has already passed ------------------------------------------

static void test_a_window_wholly_in_the_past_counts_as_a_miss_and_is_planned_again() {
    const Ticks a0 = 20000;
    bootHearingOnlyUnit0(10000, a0);

    // A refresh ran past unit 0's whole window.
    TEST_ASSERT_EQUAL_HEX8(0, trackerMissPassed(a0 + I0 + G - 1));
    TEST_ASSERT_EQUAL_HEX8(U0, trackerMissPassed(a0 + I0 + G));
    TEST_ASSERT_EQUAL_UINT8(1, trackerUnit(0).misses);

    const Listen next = trackerNextListen(a0 + I0 + G);
    TEST_ASSERT_EQUAL_UINT32(a0 + 2 * I0 - 2 * G, next.start);
    TEST_ASSERT_EQUAL_UINT32(a0 + 2 * I0 + 2 * G, next.end);
}

// --- Time is counted in ticks ---------------------------------------------------

static void test_the_tick_wrap_between_an_arrival_and_its_next_window() {
    const Ticks a0 = 0xFFFFFFFF - I0 / 2;  // the next window lies past the wrap
    bootHearingOnlyUnit0(a0 - 1000, a0);

    const Listen w = trackerNextListen(a0 + 10);
    TEST_ASSERT_EQUAL_HEX8(U0, w.waits);
    TEST_ASSERT_EQUAL_UINT32(I0 - G, (Ticks)(w.start - a0));
    TEST_ASSERT_EQUAL_UINT32(2 * G, (Ticks)(w.end - w.start));
    TEST_ASSERT_TRUE(w.start < a0);  // wrapped past zero

    TEST_ASSERT_EQUAL_HEX8(0, trackerMissPassed(w.start));
    const Arrival a = hear(0, w.start + G + 3, 1);
    TEST_ASSERT_TRUE(a.in_window);
    TEST_ASSERT_EQUAL_INT32(3, a.residual);
}

// --- Reboots --------------------------------------------------------------------

static void test_a_falling_sequence_number_is_a_reboot() {
    bootHearingOnlyUnit0(10000, 20000);
    TEST_ASSERT_FALSE(hear(0, 20000 + I0, 4021).rebooted);
    TEST_ASSERT_TRUE(hear(0, 20000 + 2 * I0, 0).rebooted);
    TEST_ASSERT_FALSE(hear(0, 20000 + 3 * I0, 1).rebooted);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_boot_searches_every_built_unit_and_never_an_unbuilt_one);
    RUN_TEST(test_a_late_search_starts_now_and_keeps_its_length);
    RUN_TEST(test_the_first_window_after_an_arrival_is_one_interval_on_with_one_guard);
    RUN_TEST(test_after_one_miss_the_window_is_two_intervals_on_with_two_guards);
    RUN_TEST(test_an_arrival_reports_its_residual_against_the_prediction);
    RUN_TEST(test_the_third_miss_in_a_row_starts_a_search_of_one_interval_and_two_guards);
    RUN_TEST(test_two_misses_then_a_packet_start_no_search_and_clear_the_count);
    RUN_TEST(test_a_failed_search_backs_off_1_h_4_h_24_h_24_h);
    RUN_TEST(test_a_unit_heard_during_its_backoff_is_tracked_and_its_backoff_cleared);
    RUN_TEST(test_two_overlapping_windows_merge_into_one_listen_waiting_for_both);
    RUN_TEST(test_windows_that_do_not_overlap_stay_separate);
    RUN_TEST(test_a_window_inside_a_search_is_folded_in);
    RUN_TEST(test_a_window_wholly_in_the_past_counts_as_a_miss_and_is_planned_again);
    RUN_TEST(test_the_tick_wrap_between_an_arrival_and_its_next_window);
    RUN_TEST(test_a_falling_sequence_number_is_a_reboot);
    return UNITY_END();
}
