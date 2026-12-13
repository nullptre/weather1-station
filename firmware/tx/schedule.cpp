#include <Arduino.h>

#include "schedule.h"

static_assert(SCHEDULE_TICKS_PER_SECOND == configTICK_RATE_HZ,
              "schedule.h's tick rate must match FreeRTOSConfig.h");
static_assert(sizeof(Ticks) == sizeof(TickType_t),
              "schedule.h's Ticks must be the width of a FreeRTOS tick");

// The watchdog counts the 32.768 kHz low-frequency clock.
static const uint32_t WDT_CLOCK_HZ = 32768;

static TickType_t interval = 0;
static TickType_t anchor   = 0;      // the deadline most recently returned
static bool       started  = false;  // has scheduleWaitDeadline() returned D(0)?

void scheduleStart(uint32_t interval_s) {
    interval = interval_s * SCHEDULE_TICKS_PER_SECOND;
    started  = false;
}

// D(0) is taken here rather than in scheduleStart() because boot is not over
// when setup() returns: at CFG_DEBUG=1 the core prints its version banner
// after setup() (cores/nRF5/main.cpp), and that has to land before D(0), not
// between it and the first packet.
//
// After that, vTaskDelayUntil() wakes at anchor + interval and advances the
// anchor by exactly that, so no tick read just before sleeping can slip into
// the period. It compares tick counts across the wrap itself, and given a
// deadline already past it returns at once and still advances the anchor
// (_spec/lessons-learned/time-is-counted-in-ticks.md). The task blocks, and
// FreeRTOS's tickless idle sleeps the CPU until the RTC compare fires.
Ticks scheduleWaitDeadline() {
    if (!started) {
        started = true;
        anchor  = xTaskGetTickCount();
        return anchor;
    }
    vTaskDelayUntil(&anchor, interval);
    return anchor;
}

// From a copy of the deadline, for the same reason as above. The overrun is
// worked out first, by signed difference so that it holds across the wrap:
// this core's vTaskDelayUntil() returns nothing that would say so.
bool scheduleWaitTransmit(Ticks deadline) {
    const bool overrun =
        (int32_t)(deadline + SCHEDULE_TRANSMIT_OFFSET - xTaskGetTickCount()) < 0;

    TickType_t reference = deadline;
    vTaskDelayUntil(&reference, SCHEDULE_TRANSMIT_OFFSET);
    return overrun;
}

Ticks scheduleNow() {
    return xTaskGetTickCount();
}

// SLEEP = Run and HALT = Pause, one reload register, and a timeout of two
// intervals: CRV + 1 counts of the 32.768 kHz clock.
void watchdogStart(uint32_t interval_s) {
    NRF_WDT->CONFIG = (WDT_CONFIG_SLEEP_Run << WDT_CONFIG_SLEEP_Pos) |
                      (WDT_CONFIG_HALT_Pause << WDT_CONFIG_HALT_Pos);
    NRF_WDT->CRV  = 2 * interval_s * WDT_CLOCK_HZ - 1;
    NRF_WDT->RREN = WDT_RREN_RR0_Enabled << WDT_RREN_RR0_Pos;
    NRF_WDT->TASKS_START = 1;
}

void watchdogFeed() {
    NRF_WDT->RR[0] = WDT_RR_RR_Reload;
}
