#include "fakes.h"

// The same contract as firmware/tx/schedule.cpp, on the fake clock.

static Ticks interval = 0;
static Ticks anchor   = 0;
static bool  started  = false;

void fakeScheduleReset() {
    interval = 0;
    anchor = 0;
    started = false;
}

void scheduleStart(uint32_t interval_s) {
    interval = interval_s * TICKS_PER_SECOND;
    started  = false;
}

Ticks scheduleWaitDeadline() {
    fake_log += 'D';
    if (!started) {
        started = true;
        anchor  = clockNow();
        return anchor;
    }
    anchor += interval;
    clockSleepUntil(anchor);
    return anchor;
}

bool scheduleWaitTransmit(Ticks deadline) {
    fake_log += 'T';
    const Ticks target  = deadline + SCHEDULE_TRANSMIT_OFFSET;
    const bool  overrun = (int32_t)(target - clockNow()) < 0;
    clockSleepUntil(target);
    return overrun;
}
