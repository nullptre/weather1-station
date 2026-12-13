#pragma once

#include <Arduino.h>

// --- The font the e-paper driver draws with -----------------------------------
//
// One monospaced bitmap font, 9 x 16 pixels per cell, printable ASCII and the
// degree sign.
// The panel is one bit per pixel, so there is no anti-aliasing to soften an
// edge and no sub-pixel positioning: the only thing that makes text on it look
// sharp is a glyph that has enough pixels of its own shape to begin with. A
// 9 x 16 cell has 144; a small font drawn in n x n blocks to reach the same
// size has the same 40-odd pixels it started with, spread over squares (see
// drawChar() in epaper.cpp).
//
// Nine pixels rather than more because the panel is only 400 px wide and the
// receiver's diagnostics have to fit across it: a 9 px cell gives 42 columns
// where 11 px gives 35 and 14 px gives 27. Nine is also where this typeface
// stops being worth drawing — below it the counters inside a, e and o close up
// and the digits stop being distinguishable at a glance.
//
// Storage: 16 rows per glyph, two bytes per row, leftmost pixel in bit 7 of the
// first byte — so 32 bytes per glyph and 3072 for the set. Read with the CPU,
// never bursted over SPI, so it is fine for it to live in flash.
static const uint8_t FONT_WIDTH     = 9;   // cell width, and the whole advance
static const uint8_t FONT_HEIGHT    = 16;  // cell height, ascender to descender
static const uint8_t FONT_ROW_BYTES = 2;   // (FONT_WIDTH + 7) / 8
static const char    FONT_DEGREE_SIGN = 0x7F;  // the degree sign, right after '~'
static const char    FONT_FIRST     = ' ';
static const char    FONT_LAST      = FONT_DEGREE_SIGN;
static const uint8_t FONT_GLYPHS    = FONT_LAST - FONT_FIRST + 1;  // 96

// The declared size is the compiler's check on the table: a definition of any
// other length is an error rather than a display that runs off the end of it.
extern const uint8_t FONT_DEJAVU_9X16[FONT_GLYPHS * FONT_ROW_BYTES * FONT_HEIGHT];

// The digit font: 24 x 34, '-' through '9', for the readings drawn large.
static const uint8_t DIGITS_WIDTH     = 24;  // cell width, and the whole advance
static const uint8_t DIGITS_HEIGHT    = 34;  // cell height
static const uint8_t DIGITS_ROW_BYTES = 3;   // (DIGITS_WIDTH + 7) / 8
static const char    DIGITS_FIRST     = '-';
static const char    DIGITS_LAST      = '9';
static const uint8_t DIGITS_GLYPHS    = DIGITS_LAST - DIGITS_FIRST + 1;  // 13

extern const uint8_t FONT_DEJAVU_24X34[DIGITS_GLYPHS * DIGITS_ROW_BYTES * DIGITS_HEIGHT];
