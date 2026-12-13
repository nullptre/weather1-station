#ifndef SCHEDULE_H
#define SCHEDULE_H

#include <stdint.h>

// When the transmitter wakes and when it transmits, counted in RTC ticks, and
// the watchdog that resets it if a cycle stops completing. Why the deadlines
// are absolute and why the watchdog is configured as it is:
// _spec/hardware-architecture.md §19, "The Cycle in Firmware".
//
// No FreeRTOS types here: the transmitter's cycle includes this header, and the
// host tests link a fake clock behind it (_spec/hardware-architecture.md §21).

// A FreeRTOS tick count. It wraps every 48.5 days; the difference of two
// counts, taken as Ticks, stays correct across the wrap.
typedef uint32_t Ticks;

// configTICK_RATE_HZ on this core; schedule.cpp checks it at compile time.
static const Ticks SCHEDULE_TICKS_PER_SECOND = 1024;

// How long after each deadline the packet goes out. It has to exceed the
// longest measurement path, so the measurement never moves the transmit
// instant (_spec/arrival-tracking.md, "Sizing the Window — Measured, Not
// Assumed"). 64 ticks is 62.5 ms: nearly three times the 22 ticks a
// measurement takes on the bench (rail settle and one SHT45 conversion;
// _spec/lessons-learned/tx-firmware-1213-bench.md), and
// above the roughly 35 ms of the worst case, four retries. The MCU sleeps
// through it, so the margin costs nothing.
static const Ticks SCHEDULE_TRANSMIT_OFFSET = 64;

// Set the interval. Call once, at boot.
void scheduleStart(uint32_t interval_s);

// Sleep until the next deadline and return it. The first call takes the
// current tick as D(0) and returns at once; after that D(n) = D(n-1) +
// interval, however long the cycle in between took.
Ticks scheduleWaitDeadline();

// Sleep until deadline + SCHEDULE_TRANSMIT_OFFSET. Returns true if that instant
// had already passed — an overrun — in which case it returns at once.
bool scheduleWaitTransmit(Ticks deadline);

// The current tick count.
Ticks scheduleNow();

// Start the watchdog with a timeout of two intervals. It keeps counting while
// the CPU sleeps and pauses only while a debugger halts the CPU. Once started,
// nothing short of a reset stops it.
void watchdogStart(uint32_t interval_s);

// Restart the watchdog's count. Once per cycle.
void watchdogFeed();

#endif  // SCHEDULE_H
