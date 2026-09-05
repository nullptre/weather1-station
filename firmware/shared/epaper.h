#pragma once

#include <Arduino.h>

// --- Waveshare 4.2-inch e-paper panel ----------------------------------------
//
// Receiver-only: the panel is the receiver's whole user interface, and a
// transmitter has none (_spec/receiver-wiring.md). 400 x 300 pixels, black and
// white, driven straight over SPI with an 11 x 16 bitmap font (font.h) — no
// graphics library.
//
// The module owns three things a caller must not have to remember:
//
//   1. The 180 s minimum between refreshes. Refreshing sooner destroys the
//      panel permanently (_spec/hardware-architecture.md section 11), so the
//      interval is enforced here rather than by the caller. epaperShowLines()
//      is safe to call every cycle; it returns false and draws nothing when it
//      is too soon.
//   2. The deep-sleep command at the end of every refresh, for the same reason.
//      There is no way to leave the panel awake through this interface.
//   3. The switched rail on D4 and the parking of CS, DC and RST. The panel is
//      powered only for the ~2 s a refresh takes, and every line into it is
//      driven low the rest of the time so it cannot back-power itself through
//      its input protection diodes.
//
// The panel shares SCK and MOSI with the CC1101, so the two must never be on
// the bus at once. Both bring the SPI peripheral up per use and take it down
// with SPI.end() afterwards, which serialises them as long as no caller
// interleaves a refresh with a radio operation.
//
// Call cc1101Begin() before epaperBegin(): it leaves the radio's CSN parked
// high, and the radio must be deselected before the panel drives the shared
// clock.

// Power the panel, reset it, run the SSD1683 initialisation and check that it
// answers, then put it back to sleep with the rail off. Prints what it found.
//
// Deliberately does not refresh: see epaperShowLines() for why the first
// refresh has to wait 180 s after boot.
//
// Safe to call with no panel wired — it reports the absence and every later
// call becomes a no-op rather than a hang. Returns true if a panel answered.
bool epaperBegin();

// True if epaperBegin() found a panel.
bool epaperPresent();

// Milliseconds until the next refresh is allowed, 0 when one is allowed now.
// Counts from boot as well as from the last refresh, so the 180 s rule holds
// across a reset too.
uint32_t epaperMsUntilRefreshAllowed();

// Draw up to 13 lines of text, up to 35 characters each, and refresh the panel:
// power the rail, initialise, write the frame, run a full update, sleep the
// panel, unpower the rail. Takes roughly two seconds, most of it waiting on
// BUSY.
//
// Returns false without touching the panel when it is absent or when fewer
// than 180 s have passed since the last refresh — which is the normal case for
// most cycles, not an error.
bool epaperShowLines(const char *const *lines, uint8_t count);
