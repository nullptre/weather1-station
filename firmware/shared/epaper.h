#pragma once

#include <Arduino.h>

#include "font.h"

// --- Waveshare 4.2-inch e-paper panel ----------------------------------------
//
// Receiver-only: the panel is the receiver's whole user interface, and a
// transmitter has none (_spec/receiver-wiring.md). 400 x 300 pixels, black and
// white, driven straight over SPI with the bitmap fonts in font.h — no graphics
// library.
//
// The module owns three things a caller must not have to remember:
//
//   1. The 180 s minimum between refreshes. Refreshing sooner destroys the
//      panel permanently (_spec/hardware-architecture.md section 11), so the
//      interval is enforced here rather than by the caller. epaperShow() is
//      safe to call every cycle; it returns false and leaves the panel alone
//      when it is too soon.
//   2. The deep-sleep command at the end of every refresh, for the same reason.
//      There is no way to leave the panel awake through this interface.
//   3. Parking the panel between refreshes. It stays on the permanent 3.3 V
//      rail, so RST is held low and CS parked high the rest of the time: the
//      controller is not driving, and it cannot mistake the radio's traffic on
//      the shared bus for commands.
//
// The panel shares SCK and MOSI with the CC1101, so the two must never be on
// the bus at once. Both bring the SPI peripheral up per use and take it down
// with SPI.end() afterwards, which serialises them as long as no caller
// interleaves a refresh with a radio operation.
//
// Call cc1101Begin() before epaperBegin(): it leaves the radio's CSN parked
// high, and the radio must be deselected before the panel drives the shared
// clock.

// The panel in pixels, which a scene is laid out against.
static const uint16_t EPAPER_WIDTH  = 400;
static const uint16_t EPAPER_HEIGHT = 300;

// The manufacturer's minimum interval between refreshes, which epaperShow()
// enforces. Public so that a caller scheduling refreshes never restates it.
static const uint32_t EPAPER_MIN_REFRESH_MS = 180000;

// Reset the panel, run the SSD1683 initialisation and check that it answers,
// then put it back to sleep and park it. Prints what it found.
//
// Deliberately does not refresh: see epaperShow() for why the first refresh
// has to wait 180 s after boot.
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

// --- Drawing a scene ----------------------------------------------------------
//
// A scene is drawn into the driver's framebuffer and then shown with
// epaperShow(). The drawing calls only write into the framebuffer, never to
// the panel or the bus. Anything drawn off the panel is clipped.

// Start a scene: all white.
void epaperClear();

// Draw `text` one glyph per character, the first cell's top-left corner at
// (x, y), and return the x just past the last character's advance. Each
// character advances by its glyph's own advance, which is the cell width unless
// the font says otherwise. The font's baseline is font.baseline rows below y. A
// character the font does not carry leaves a blank cell.
uint16_t epaperDrawText(uint16_t x, uint16_t y, const char *text, const Font &font);

// Fill a rectangle with black.
void epaperFillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h);

// Clear a rectangle to white.
void epaperClearRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h);

// Flip every pixel in a rectangle, black to white and white to black.
void epaperInvertRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h);

// Draw a 1 px black line from (x0, y0) to (x1, y1), either end possibly off the panel.
void epaperDrawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1);

// Show the scene drawn since epaperClear(): wake the panel, initialise, write
// the frame, run a full update, sleep the panel and park it again. Takes
// roughly two seconds, most of it waiting on BUSY.
//
// With `inverted`, the whole scene is flipped: white text on a black
// background, margins and all. It costs exactly what an ordinary refresh costs
// — the full-update waveform drives every pixel to its target either way.
//
// Returns false without touching the panel when it is absent or when fewer
// than 180 s have passed since the last refresh — which is the normal case for
// most cycles, not an error.
bool epaperShow(bool inverted = false);
