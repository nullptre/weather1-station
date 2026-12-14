#include <Arduino.h>

#include "clock.h"

static_assert(TICKS_PER_SECOND == configTICK_RATE_HZ,
              "clock.h's tick rate must match FreeRTOSConfig.h");
static_assert(sizeof(Ticks) == sizeof(TickType_t),
              "clock.h's Ticks must be the width of a FreeRTOS tick");

// The watchdog counts the 32.768 kHz low-frequency clock.
static const uint32_t WDT_CLOCK_HZ = 32768;

Ticks clockNow() {
    return xTaskGetTickCount();
}

// vTaskDelayUntil() from a reference read here, so the wake is the target
// itself and not a duration started after some work. The task blocks, and
// FreeRTOS's tickless idle sleeps the CPU until the RTC compare fires.
void clockSleepUntil(Ticks target) {
    TickType_t reference = xTaskGetTickCount();
    const int32_t remaining = (int32_t)(target - reference);
    if (remaining <= 0) {
        return;
    }
    vTaskDelayUntil(&reference, (TickType_t)remaining);
}

// SLEEP = Run and HALT = Pause, one reload register, and a timeout of two
// periods: CRV + 1 counts of the 32.768 kHz clock.
void watchdogStart(uint32_t period_s) {
    NRF_WDT->CONFIG = (WDT_CONFIG_SLEEP_Run << WDT_CONFIG_SLEEP_Pos) |
                      (WDT_CONFIG_HALT_Pause << WDT_CONFIG_HALT_Pos);
    NRF_WDT->CRV  = 2 * period_s * WDT_CLOCK_HZ - 1;
    NRF_WDT->RREN = WDT_RREN_RR0_Enabled << WDT_RREN_RR0_Pos;
    NRF_WDT->TASKS_START = 1;
}

void watchdogFeed() {
    NRF_WDT->RR[0] = WDT_RR_RR_Reload;
}
