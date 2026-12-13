#include "fakes.h"

// The same contract as firmware/tx/schedule.cpp, on a clock the tests drive.
// Like vTaskDelayUntil(), a wait whose target has already passed returns at
// once, and "passed" is a signed tick difference, so it holds across the wrap.

std::string  fake_log;
FakeWatchdog fake_watchdog;

static Ticks now      = 0;
static Ticks interval = 0;
static Ticks anchor   = 0;
static bool  started  = false;

void fakeClockSet(Ticks ticks) {
    now = ticks;
}

void fakeClockAdvance(Ticks ticks) {
    now += ticks;
}

static void sleepUntil(Ticks target) {
    if ((int32_t)(target - now) > 0) {
        now = target;
    }
}

void fakeScheduleReset() {
    now = 0;
    interval = 0;
    anchor = 0;
    started = false;
    fake_watchdog = FakeWatchdog();
    fake_log.clear();
}

void scheduleStart(uint32_t interval_s) {
    interval = interval_s * SCHEDULE_TICKS_PER_SECOND;
    started  = false;
}

Ticks scheduleWaitDeadline() {
    fake_log += 'D';
    if (!started) {
        started = true;
        anchor  = now;
        return anchor;
    }
    anchor += interval;
    sleepUntil(anchor);
    return anchor;
}

bool scheduleWaitTransmit(Ticks deadline) {
    fake_log += 'T';
    const Ticks target  = deadline + SCHEDULE_TRANSMIT_OFFSET;
    const bool  overrun = (int32_t)(target - now) < 0;
    sleepUntil(target);
    return overrun;
}

Ticks scheduleNow() {
    return now;
}

void watchdogStart(uint32_t interval_s) {
    fake_watchdog.started    = true;
    fake_watchdog.interval_s = interval_s;
}

void watchdogFeed() {
    fake_log += 'F';
    fake_watchdog.feeds++;
    fake_watchdog.fed_at = now;
}
