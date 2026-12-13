#pragma once

#include <Arduino.h>

// --- On-board telemetry ------------------------------------------------------
//
// Housekeeping readings taken from the nRF52840 itself, using no external parts
// and no GPIO pins. Everything here is polled on demand and leaves its
// peripheral disabled afterwards, so none of it costs standing current.
//
// What this board can and cannot measure about its own power:
//
//   Supply voltage  -- YES, and it is nearly free. The SAADC has an internal
//     input hard-wired to the chip's own VDD pin, which on the XIAO *is* the
//     3V3 rail. See readVddMillivolts().
//
//   Supply current  -- NO. Measuring current needs a sense element in series
//     with the supply and there is none: the nRF52840 has no current-sense
//     peripheral, and the XIAO carries no shunt, no fuel-gauge chip
//     (MAX17048 / LC709203F class) and no INA219-style monitor. There is no
//     register to read and no trick to recover it -- a chip cannot see its own
//     supply current from the inside.
//
//   Power consumption -- follows from current, so it cannot be measured either.
//     It could be *modelled* from per-state durations times a bench-measured
//     current, but that is an estimate dressed up as a reading and this module
//     deliberately does not do it. Everything reported here is measured.
//
// Ordering note: telemetryBegin() reconfigures the ADC for 12-bit, 16x
// oversampled readings. Anything that wants raw noise out of the ADC --
// notably seeding random() from a floating pin -- has to run BEFORE it, since
// averaging is exactly what destroys that noise.

// Configure the SAADC for supply-rail readings, calibrate it, and print a
// one-off boot summary (reset reason, rail voltage, die temperature, USB).
// Call once from setup(), after any raw analogRead() used for entropy.
void telemetryBegin();

// Print one line of current telemetry. Cheap enough to call every cycle.
void telemetryReport(uint32_t cycle);

// Individual readings, for callers that want the values rather than a log line
// (a radio packet, the display, a brownout decision).
uint16_t readVddMillivolts();     // 3V3 rail, millivolts
float    readDieTemperatureC();   // nRF52840 die temperature, degrees C
bool     usbPowered();            // is 5 V present on the USB connector?

// Rail extremes since boot. The minimum is the interesting one: it catches the
// droop when something heavy switches on, which is how a supply that is too
// weak announces itself long before it browns the board out.
uint16_t vddMinMillivolts();
uint16_t vddMaxMillivolts();

// Human-readable decode of the value from the core's readResetReason().
const char* resetReasonText(uint32_t reas);
