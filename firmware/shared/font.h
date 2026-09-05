#pragma once

#include <Arduino.h>

// --- The font the e-paper driver draws with -----------------------------------
//
// One monospaced bitmap font, 11 x 16 pixels per cell, printable ASCII only.
// The panel is one bit per pixel, so there is no anti-aliasing to soften an
// edge and no sub-pixel positioning: the only thing that makes text on it look
// sharp is a glyph that has enough pixels of its own shape to begin with. An
// 11 x 16 cell has 176; a small font drawn in n x n blocks to reach the same
// size has the same 40-odd pixels it started with, spread over squares (see
// drawChar() in epaper.cpp).
//
// This size rather than a larger one because the panel is only 400 px wide and
// a line of diagnostics has to fit on it: an 11 px cell gives 35 columns where
// a 14 px cell gives 27. It is also as narrow as the family goes without losing
// the detail that makes it worth drawing — the next size down is 7 x 12.
//
// Storage: 16 rows per glyph, two bytes per row, leftmost pixel in bit 7 of the
// first byte — so 32 bytes per glyph and 3040 for the set. Read with the CPU,
// never bursted over SPI, so it is fine for it to live in flash.
static const uint8_t FONT_WIDTH     = 11;  // cell width, and the whole advance
static const uint8_t FONT_HEIGHT    = 16;  // cell height, ascender to descender
static const uint8_t FONT_ROW_BYTES = 2;   // (FONT_WIDTH + 7) / 8
static const char    FONT_FIRST     = ' ';
static const char    FONT_LAST      = '~';
static const uint8_t FONT_GLYPHS    = FONT_LAST - FONT_FIRST + 1;  // 95

// The declared size is the compiler's check on the table: a definition of any
// other length is an error rather than a display that runs off the end of it.
extern const uint8_t FONT_COURIER_11X16[FONT_GLYPHS * FONT_ROW_BYTES * FONT_HEIGHT];
