#pragma once

#include <Arduino.h>

// --- On-board QSPI flash -----------------------------------------------------
//
// The XIAO nRF52840 carries a 2 MB Puya P25Q16H flash chip wired to the
// nRF52840's QSPI peripheral (the PIN_QSPI_* pins in the board's variant.h).
// Nothing in this sketch stores anything there yet, but the chip powers up in
// standby and stays there, drawing ISB1 = 18 uA typical — on its own nearly
// twice the whole ~10 uA idle budget, and roughly six times what the sleeping
// MCU costs. The datasheet is explicit that simply deselecting the chip is not
// enough: "When CS# goes high, it's only in standby mode not deep power-down
// mode." Only the 0xB9 command drops it to ISB2 = 1.0 uA typical.
//
// Only the transport layer of Adafruit's SPIFlash library is used — raw chip
// commands plus reads — so the SdFat filesystem it can also provide never gets
// compiled in.
//
// The pairing to keep in mind when calling any of this: flashSleep() leaves both
// the chip and the QSPI peripheral off, and nothing but flashWake() can bring
// them back — not even a reset, which does not power-cycle the chip.

// Wake the chip and identify it once, printing what was found. Call from
// setup(), before any other call here.
//
// A reset — including the one at the end of every firmware upload — does not
// power-cycle the flash, so a previous run may have left it in deep power-down
// and still asleep right here. This wakes it first for that reason; see the
// deadlock that works around, at flashWake() in flash.cpp.
//
// Returns true if a chip answered. Leaves the chip awake and the QSPI
// peripheral up; a caller that is about to sleep should call flashSleep().
bool flashBegin();

// True if flashBegin() found a chip.
bool flashPresent();

// Put the flash chip into deep power-down and switch off the QSPI peripheral
// that talks to it. Both halves are needed and neither substitutes for the
// other; skipping either one on its own blows the idle budget.
void flashSleep();

// Bring the chip and the QSPI peripheral back up after flashSleep().
void flashWake();

// Show that the chip really came back: ask for its JEDEC id, then read a few
// bytes from a random address, and print both. Call after flashWake().
//
// Reports and returns instead of hanging or lying when the chip does not
// answer, which is the whole point of running it every cycle.
void flashVerify(uint32_t cycle);
