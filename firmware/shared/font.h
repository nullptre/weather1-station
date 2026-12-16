#pragma once

#include <Arduino.h>

// --- The fonts the e-paper driver draws with ----------------------------------
//
// Five monospaced bitmap fonts, all DejaVu Sans Mono: a 9 x 16 text font,
// printable ASCII and the degree sign (font.cpp); a 30 x 38 reading font, the
// characters of a temperature and a humidity with their units, for
// experiments-rx's readings drawn large (font_reading.cpp); and the three the
// receiver draws its large reading in, 80 x 102 digits for the temperature
// (font_large.cpp), 40 x 51 digits for the humidity (font_digits.cpp) and
// 20 x 25 units (font_units.cpp).
//
// The panel is one bit per pixel, so there is no anti-aliasing to soften an
// edge and no sub-pixel positioning: the only thing that makes text on it look
// sharp is a glyph that has enough pixels of its own shape to begin with. A
// 9 x 16 cell has 144; a small font drawn in n x n blocks to reach the same
// size has the same 40-odd pixels it started with, spread over squares (see
// drawChar() in epaper.cpp).
//
// Nine pixels for the text rather than more because the panel is only 400 px
// wide and the receiver's diagnostics have to fit across it: a 9 px cell gives
// 42 columns where 11 px gives 35 and 14 px gives 27. Nine is also where this
// typeface stops being worth drawing — below it the counters inside a, e and o
// close up and the digits stop being distinguishable at a glance.
//
// The reading font is the typeface rasterised again at em 50, not the text
// font magnified, for the same reason: drawn at 2x or 3x, a text glyph keeps
// its 144 pixels of shape as 2 px bars and staircase diagonals. It carries the
// units as well as the digits, so a unit reads as part of its value: as tall,
// and on the same baseline. Em 50 is the largest size at which both readings
// at their widest, -45.0°C and 119.0%, fit on one row between the panel's
// margins and stay apart: they take 362 of the 378 px, and at em 52 the gap
// between them falls to 5 px and they run together.
//
// Its decimal point is narrow, and that is what lets the font reach em 50:
// with the point in a full cell, the two readings would need 398 px, 20 more
// than the row has. The point's ink is 6 px wide, so it advances
// READING_POINT_ADVANCE, its ink and 3 px either side, rather than the 30 px
// cell. Its bitmap still fills the cell, so every glyph in the table is the
// same size; the columns past the advance are blank, and drawing only ever
// sets black pixels, so they never erase the glyph that follows.
//
// The receiver's fonts are rasterised the same way: the temperature's digits at
// em 134, with the same narrow point advancing LARGE_POINT_ADVANCE; the
// humidity's at em 67, with DIGITS_POINT_ADVANCE; and the units at em 34, half
// the humidity's digits and a quarter of the temperature's. Every cell's top
// row is where the round glyphs start, so units drawn at the digits' y have
// their tops level with the digits'. Why these sizes:
// _spec/receiver-display.md, "How Large the Reading Is".
//
// Storage: each glyph is its cell's rows in order, each row (width + 7) / 8
// bytes with the leftmost pixel in bit 7 of the first byte, and the glyphs run
// in the order of the font's character list. That is 32 bytes per glyph and
// 3072 for the text font, 152 per glyph and 2280 for the reading font, 1020 per
// glyph and 13 260 for the large font, 255 per glyph and 3060 for the digit
// font, and 75 per glyph and 225 for the unit font. Read with the CPU, never
// bursted over SPI, so it is fine for them to live in flash.
//
// Each table's declared size is built from its own constants, which its
// descriptor carries too, so the driver never reads past the end of it: a
// definition with too many bytes is a compile error, and one with too few is
// padded with blank rows. Each character list and advance table is checked
// against the same glyph count, so one of the wrong length is a compile error
// as well.

// A font as the driver draws it. A character the font does not carry advances
// one blank cell.
struct Font {
    const uint8_t *glyphs;
    const char    *chars;     // the characters carried, in table order
    const uint8_t *advances;  // per glyph, in table order; null: each advances `width`
    uint8_t width;            // cell width, and the advance of a character not carried
    uint8_t height;           // cell height
    uint8_t row_bytes;        // (width + 7) / 8
    uint8_t baseline;         // rows from the top of the cell to the baseline
};

// The degree sign's code in every font that carries one, right after '~'.
static const char FONT_DEGREE_SIGN = 0x7F;

// The text font: 9 x 16, ' ' through '~' and the degree sign.
static const uint8_t FONT_WIDTH     = 9;
static const uint8_t FONT_HEIGHT    = 16;  // ascender to descender
static const uint8_t FONT_ROW_BYTES = 2;
static const uint8_t FONT_BASELINE  = 12;
static const uint8_t FONT_GLYPHS    = 96;

extern const uint8_t FONT_DEJAVU_9X16[FONT_GLYPHS * FONT_ROW_BYTES * FONT_HEIGHT];
extern const Font    FONT_TEXT;

// The reading font, experiments-rx's: 30 x 38, '%', '-', '.', '0' through '9',
// 'C' and the degree sign.
static const uint8_t READING_WIDTH         = 30;
static const uint8_t READING_HEIGHT        = 38;
static const uint8_t READING_ROW_BYTES     = 4;
static const uint8_t READING_BASELINE      = 37;
static const uint8_t READING_GLYPHS        = 15;
static const uint8_t READING_POINT_ADVANCE = 12;  // the point's 6 px of ink, 3 px either side

extern const uint8_t FONT_DEJAVU_30X38[READING_GLYPHS * READING_ROW_BYTES * READING_HEIGHT];
extern const Font    FONT_READING;

// The receiver's temperature font: 80 x 102, '+', '-' (the minus sign's
// glyph), '.' and '0' through '9'.
static const uint8_t LARGE_WIDTH         = 80;
static const uint8_t LARGE_HEIGHT        = 102;
static const uint8_t LARGE_ROW_BYTES     = 10;
static const uint8_t LARGE_BASELINE      = 100;
static const uint8_t LARGE_GLYPHS        = 13;
static const uint8_t LARGE_POINT_ADVANCE = 22;  // the point's 16 px of ink, 3 px either side

extern const uint8_t FONT_DEJAVU_80X102[LARGE_GLYPHS * LARGE_ROW_BYTES * LARGE_HEIGHT];
extern const Font    FONT_LARGE;

// The receiver's digit font: 40 x 51, '-', '.' and '0' through '9'.
static const uint8_t DIGITS_WIDTH         = 40;
static const uint8_t DIGITS_HEIGHT        = 51;
static const uint8_t DIGITS_ROW_BYTES     = 5;
static const uint8_t DIGITS_BASELINE      = 50;
static const uint8_t DIGITS_GLYPHS        = 12;
static const uint8_t DIGITS_POINT_ADVANCE = 14;  // the point's 8 px of ink, 3 px either side

extern const uint8_t FONT_DEJAVU_40X51[DIGITS_GLYPHS * DIGITS_ROW_BYTES * DIGITS_HEIGHT];
extern const Font    FONT_DIGITS;

// The receiver's unit font: 20 x 25, '%', 'C' and the degree sign. Nothing
// reaches below its baseline, which is the cell's bottom edge.
static const uint8_t UNITS_WIDTH     = 20;
static const uint8_t UNITS_HEIGHT    = 25;
static const uint8_t UNITS_ROW_BYTES = 3;
static const uint8_t UNITS_BASELINE  = 25;
static const uint8_t UNITS_GLYPHS    = 3;

extern const uint8_t FONT_DEJAVU_20X25[UNITS_GLYPHS * UNITS_ROW_BYTES * UNITS_HEIGHT];
extern const Font    FONT_UNITS;
