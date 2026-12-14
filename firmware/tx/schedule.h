#ifndef SCHEDULE_H
#define SCHEDULE_H

#include <stdint.h>

#include "clock.h"

// When the transmitter wakes and when it transmits, counted in RTC ticks. Why
// the deadlines are absolute: _spec/hardware-architecture.md §19, "The Cycle
// in Firmware".
//
// No FreeRTOS types here: the transmitter's cycle includes this header, and the
// host tests link a fake behind it (_spec/hardware-architecture.md §21).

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

#endif  // SCHEDULE_H
