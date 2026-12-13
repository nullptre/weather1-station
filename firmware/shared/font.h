#pragma once

#include <Arduino.h>

// --- The fonts the e-paper driver draws with ----------------------------------
//
// Two monospaced bitmap fonts, both DejaVu Sans Mono: a 9 x 16 text font,
// printable ASCII and the degree sign (font.cpp), and a 24 x 34 digit font,
// '-' through '9', for the readings drawn large (font_digits.cpp).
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
// Storage: each glyph is its cell's rows in order, each row (width + 7) / 8
// bytes with the leftmost pixel in bit 7 of the first byte, and the glyphs run
// in the order of the font's character list. That is 32 bytes per glyph and
// 3072 for the text font, 102 per glyph and 1326 for the digits. Read with the
// CPU, never bursted over SPI, so it is fine for them to live in flash.
//
// Each table's declared size is built from its own constants, which its
// descriptor carries too, so the driver never reads past the end of it: a
// definition with too many bytes is a compile error, and one with too few is
// padded with blank rows. Each character list is checked against the same
// glyph count, so a list of the wrong length is a compile error as well.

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

// The text font: 9 x 16, ' ' through '~' and the degree sign.
static const uint8_t FONT_WIDTH       = 9;
static const uint8_t FONT_HEIGHT      = 16;  // ascender to descender
static const uint8_t FONT_ROW_BYTES   = 2;
static const uint8_t FONT_BASELINE    = 12;
static const char    FONT_DEGREE_SIGN = 0x7F;  // right after '~'
static const uint8_t FONT_GLYPHS      = 96;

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
