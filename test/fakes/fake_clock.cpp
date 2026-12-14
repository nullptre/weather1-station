#include "fakes.h"

// The same contract as firmware/shared/clock.cpp, on a clock the tests drive.
// Like vTaskDelayUntil(), a wait whose target has already passed returns at
// once, and "passed" is a signed tick difference, so it holds across the wrap.

FakeWatchdog fake_watchdog;

static Ticks now = 0;

void fakeClockSet(Ticks ticks) {
    now = ticks;
}

void fakeClockAdvance(Ticks ticks) {
    now += ticks;
}

void fakeClockReset() {
    now = 0;
    fake_watchdog = FakeWatchdog();
}

Ticks clockNow() {
    return now;
}

void clockSleepUntil(Ticks target) {
    if ((int32_t)(target - now) > 0) {
        now = target;
    }
}

void watchdogStart(uint32_t period_s) {
    fake_watchdog.started  = true;
    fake_watchdog.period_s = period_s;
    fake_watchdog.fed_at   = now;
}

void watchdogFeed() {
    fake_log += 'F';
    fake_watchdog.feeds++;
    const Ticks unfed = now - fake_watchdog.fed_at;
    if (unfed > fake_watchdog.longest_unfed) {
        fake_watchdog.longest_unfed = unfed;
    }
    fake_watchdog.fed_at = now;
}
