#pragma once

#include <Arduino.h>

// --- The font the e-paper driver draws with -----------------------------------
//
// One monospaced bitmap font, 14 x 20 pixels per cell, printable ASCII only.
// The panel is one bit per pixel, so there is no anti-aliasing to soften an
// edge and no sub-pixel positioning: the only thing that makes text on it look
// sharp is a glyph that has enough pixels of its own shape to begin with. A
// 14 x 20 cell has 280; a small font drawn in n x n blocks to reach the same
// size has the same 40-odd pixels it started with, spread over squares (see
// drawChar() in epaper.cpp).
//
// Storage: 20 rows per glyph, two bytes per row, leftmost pixel in bit 7 of the
// first byte — so 40 bytes per glyph and 3800 for the set. Read with the CPU,
// never bursted over SPI, so it is fine for it to live in flash.
static const uint8_t FONT_WIDTH     = 14;  // cell width, side bearings included
static const uint8_t FONT_HEIGHT    = 20;  // cell height, ascender to descender
static const uint8_t FONT_ROW_BYTES = 2;   // (FONT_WIDTH + 7) / 8
static const char    FONT_FIRST     = ' ';
static const char    FONT_LAST      = '~';
static const uint8_t FONT_GLYPHS    = FONT_LAST - FONT_FIRST + 1;  // 95

// The declared size is the compiler's check on the table: a definition of any
// other length is an error rather than a display that runs off the end of it.
extern const uint8_t FONT_COURIER_14X20[FONT_GLYPHS * FONT_ROW_BYTES * FONT_HEIGHT];
