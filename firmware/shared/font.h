#pragma once

#include <Arduino.h>

// --- The fonts the e-paper driver draws with ----------------------------------
//
// Three monospaced bitmap fonts, all DejaVu Sans Mono: a 9 x 16 text font,
// printable ASCII and the degree sign (font.cpp); a 24 x 34 digit font, '-'
// through '9' (font_digits.cpp); and a 30 x 38 reading font, the characters of
// a temperature and a humidity with their units, for the readings drawn large
// (font_reading.cpp).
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
// The large digits are the typeface rasterised again at em 40, not the text
// font magnified, for the same reason: drawn at 2x or 3x, a text glyph keeps
// its 144 pixels of shape as 2 px bars and staircase diagonals. Em 40 is the
// largest size at which both readings at their widest, -40.00 °C and
// 100.00 %RH, fit side by side between the panel's margins.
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
// cell. Its bitmap still fills the
// cell, so every glyph in the table is the same size; the columns past the
// advance are blank, and drawing only ever sets black pixels, so they never
// erase the glyph that follows.
//
// Storage: each glyph is its cell's rows in order, each row (width + 7) / 8
// bytes with the leftmost pixel in bit 7 of the first byte, and the glyphs run
// in the order of the font's character list. That is 32 bytes per glyph and
// 3072 for the text font, 102 per glyph and 1326 for the digits, 152 per glyph
// and 2280 for the reading font. Read with the CPU, never bursted over SPI, so
// it is fine for them to live in flash.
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

// The digit font: 24 x 34, '-' through '9'.
static const uint8_t DIGITS_WIDTH     = 24;
static const uint8_t DIGITS_HEIGHT    = 34;
static const uint8_t DIGITS_ROW_BYTES = 3;
static const uint8_t DIGITS_BASELINE  = 30;
static const uint8_t DIGITS_GLYPHS    = 13;

extern const uint8_t FONT_DEJAVU_24X34[DIGITS_GLYPHS * DIGITS_ROW_BYTES * DIGITS_HEIGHT];
extern const Font    FONT_DIGITS;

// The reading font: 30 x 38, '%', '-', '.', '0' through '9', 'C' and the
// degree sign.
static const uint8_t READING_WIDTH         = 30;
static const uint8_t READING_HEIGHT        = 38;
static const uint8_t READING_ROW_BYTES     = 4;
static const uint8_t READING_BASELINE      = 37;
static const uint8_t READING_GLYPHS        = 15;
static const uint8_t READING_POINT_ADVANCE = 12;  // the point's 6 px of ink, 3 px either side

extern const uint8_t FONT_DEJAVU_30X38[READING_GLYPHS * READING_ROW_BYTES * READING_HEIGHT];
extern const Font    FONT_READING;
