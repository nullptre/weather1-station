#ifndef CLOCK_H
#define CLOCK_H

#include <stdint.h>

// The RTC tick clock every firmware here schedules by, and the watchdog that
// resets a board whose schedule stops making progress. Why time is counted in
// ticks and waited for as absolute instants:
// _spec/lessons-learned/time-is-counted-in-ticks.md. Why the watchdog is
// configured as it is: _spec/hardware-architecture.md §19, "The Cycle in
// Firmware".
//
// No FreeRTOS types here: the transmitter's cycle and the receiver's step
// include this header, and the host tests link a fake clock behind it
// (_spec/hardware-architecture.md §21).

// A FreeRTOS tick count. It wraps every 48.5 days; the difference of two
// counts, taken as Ticks, stays correct across the wrap.
typedef uint32_t Ticks;

// configTICK_RATE_HZ on this core; clock.cpp checks it at compile time.
static const Ticks TICKS_PER_SECOND = 1024;

// The current tick count.
Ticks clockNow();

// Sleep until the given tick. Returns at once if it has already passed, judged
// by signed difference so that it holds across the wrap.
void clockSleepUntil(Ticks target);

// Start the watchdog with a timeout of two periods. It keeps counting while
// the CPU sleeps and pauses only while a debugger halts the CPU. Once started,
// nothing short of a reset stops it.
void watchdogStart(uint32_t period_s);

// Restart the watchdog's count.
void watchdogFeed();

#endif  // CLOCK_H
