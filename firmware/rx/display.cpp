#include <Arduino.h>

#include "display.h"
#include "epaper.h"
#include "font.h"
#include "pattern.h"
#include "telemetry.h"

// The receiver's panel, drawn from the scene's strings over a background
// pattern: the large reading, the diagnostics table and the counters line.
// What it shows and why: _spec/receiver-display.md. Every string is composed
// and tested in scene.cpp, and the pattern in pattern.cpp; this file only
// places them.

static_assert(SCENE_DEGREE_SIGN == FONT_DEGREE_SIGN,
              "scene.h's degree sign must match font.h's");

// 42 text columns across 400 px, 11 px left over each side.
static const uint16_t MARGIN_X = 11;
static_assert(2 * MARGIN_X + SCENE_COLUMNS * FONT_WIDTH <= EPAPER_WIDTH,
              "the scene's lines must fit between the margins");

// The text font's cell is 16 rows, its ink rows 1..14, so 6 px of leading
// leaves 8 px clear between one line's ink and the next.
static const uint16_t LEADING = 6;
static const uint16_t PITCH   = FONT_HEIGHT + LEADING;

// Each piece of text sits on a blank box this far past it.
static const uint16_t BOX_MARGIN = 4;

// The temperature sits at the top left, the humidity under it beside the table,
// and the table and the counters at the bottom, laid out up from it:
// _spec/receiver-display.md, "How Large the Reading Is" and "The Diagnostics
// Table". The counters' last ink row, the cell's row 14, is MARGIN_X above the
// bottom edge, and the temperature's round digits start MARGIN_X below the top.
static const uint16_t TEMPERATURE_Y = MARGIN_X;
static const uint16_t COUNTERS_Y    = EPAPER_HEIGHT - MARGIN_X - (FONT_HEIGHT - 1);

// The table's header, level with the humidity's top: one PITCH between its
// lines, and PITCH + LEADING from its last line to the counters.
static const uint16_t TABLE_Y = COUNTERS_Y - LEADING - SCENE_TABLE_LINES * PITCH;

// The table's lines share one left edge, so that the table at its widest
// values ends at the right margin.
static const uint16_t TABLE_X = EPAPER_WIDTH - MARGIN_X - SCENE_TABLE_COLUMNS * FONT_WIDTH;
static_assert(TABLE_X >= MARGIN_X, "the table must fit between the margins");

// A boxed column is inverted, its header and its five values, from BOXED_PAD
// before its field's 6 characters to BOXED_PAD past them, and from BOXED_ABOVE
// rows above the header's cell to the last row of the °C line's cell. Why:
// _spec/receiver-display.md, "Showing a Search". epaperShow() flips the whole
// frame afterwards on alternate refreshes, so the box is always the opposite
// polarity to the table around it.
static const uint16_t BOXED_PAD   = 2;
static const uint16_t BOXED_ABOVE = 1;
static const uint8_t  BOXED_CHARS = SCENE_UNIT_COLUMNS - 1;  // the field less its space
static_assert(2 * BOXED_PAD < FONT_WIDTH,
              "the fields are one space apart, so two boxes must not meet, nor one reach a "
              "neighbour's character or the labels");
static_assert(BOXED_PAD <= BOX_MARGIN && BOXED_ABOVE <= BOX_MARGIN,
              "a boxed column must stay inside the table's blank box");

// The reading: the temperature's digits in FONT_LARGE and the humidity's in
// FONT_DIGITS, each unit in FONT_UNITS drawn at its digits' y, which top-aligns
// them (font.h). Each value is right-aligned in its field at the left margin,
// so the digits hold still as it changes: it starts a digit cell in for every
// character it is short. The temperature's field holds a sign, two digits, the
// point's narrow advance and a digit, and every temperature has its point, so
// its °C always ends at TEMPERATURE_END. The humidity's field is three digit
// cells, whole percent. Each unit follows its value 4 px later.
static const uint8_t  TEMPERATURE_CHARS = 5;
static const uint8_t  HUMIDITY_CHARS    = 3;
static const uint16_t UNIT_GAP          = 4;
static const uint16_t TEMPERATURE_END   = MARGIN_X + (TEMPERATURE_CHARS - 1) * LARGE_WIDTH +
                                          LARGE_POINT_ADVANCE + UNIT_GAP + 2 * UNITS_WIDTH;
static const uint16_t HUMIDITY_END =
    MARGIN_X + HUMIDITY_CHARS * DIGITS_WIDTH + UNIT_GAP + UNITS_WIDTH;

// The °C reaches into the right margin; its box runs on to the panel's edge,
// where epaperClearRect() clips it.
static_assert(TEMPERATURE_END <= EPAPER_WIDTH, "the temperature's °C must stay on the panel");

// Only the background pattern shows between the boxes, at least BOX_MIN_GAP of
// it.
static const uint16_t BOX_MIN_GAP = 10;
static_assert(TABLE_X - BOX_MARGIN >= HUMIDITY_END + BOX_MARGIN + BOX_MIN_GAP,
              "the table's box must stay BOX_MIN_GAP clear of the humidity's; a third built "
              "transmitter widens the table into it, so building one needs a new layout");
static_assert(TABLE_Y - BOX_MARGIN >= TEMPERATURE_Y + LARGE_HEIGHT + BOX_MARGIN + BOX_MIN_GAP,
              "the table's and the humidity's boxes must stay BOX_MIN_GAP below the "
              "temperature's");

// Where a value starts in its field of `chars` cells, each `width` wide, at
// `field_x`.
static uint16_t readingX(uint16_t field_x, uint8_t chars, uint8_t width, const char *value) {
    return field_x + (chars - strlen(value)) * width;
}

static void drawReading(uint16_t x, uint16_t y, const char *value, const Font &font,
                        const char *unit) {
    const uint16_t end = epaperDrawText(x, y, value, font);
    epaperDrawText(end + UNIT_GAP, y, unit, FONT_UNITS);
}

// A blank box BOX_MARGIN past the text that runs from x to end and from top
// down `height` rows.
static void clearBox(uint16_t x, uint16_t top, uint16_t end, uint16_t height) {
    epaperClearRect(x - BOX_MARGIN, top - BOX_MARGIN, end - x + 2 * BOX_MARGIN,
                    height + 2 * BOX_MARGIN);
}

// Invert the table's column `c`, as BOXED_PAD describes. Each field is
// right-aligned, so its 6 characters end where the field does.
static void invertColumn(uint8_t c) {
    const uint16_t end = TABLE_X + (SCENE_LABEL_COLUMNS + (c + 1) * SCENE_UNIT_COLUMNS) * FONT_WIDTH;
    epaperInvertRect(end - BOXED_CHARS * FONT_WIDTH - BOXED_PAD, TABLE_Y - BOXED_ABOVE,
                     BOXED_CHARS * FONT_WIDTH + 2 * BOXED_PAD,
                     BOXED_ABOVE + (SCENE_TABLE_LINES - 1) * PITCH + FONT_HEIGHT);
}

// Each refresh's seed for the pattern, from the nRF52840's RNG peripheral.
// Nothing here brings up the SoftDevice; a change that does must switch to
// sd_rand_application_vector_get().
static uint32_t rngSeed() {
    uint32_t seed          = 0;
    NRF_RNG->EVENTS_VALRDY = 0;
    NRF_RNG->TASKS_START   = 1;
    for (uint8_t i = 0; i < 4; i++) {
        while (NRF_RNG->EVENTS_VALRDY == 0) {
        }
        NRF_RNG->EVENTS_VALRDY = 0;
        seed                   = seed << 8 | NRF_RNG->VALUE;
    }
    NRF_RNG->TASKS_STOP = 1;
    return seed;
}

// Flips on every refresh the panel takes: _spec/receiver-display.md, "The Background Alternates".
static bool inverted = false;

bool displayShow(const SceneInput &input) {
    SceneInput in = input;
    in.rail_mv    = readVddMillivolts();
    in.usb        = usbPowered();

    SceneText text;
    sceneCompose(in, &text);

    const uint16_t temperature_x =
        readingX(MARGIN_X, TEMPERATURE_CHARS, LARGE_WIDTH, text.temperature);
    const uint16_t humidity_x = readingX(MARGIN_X, HUMIDITY_CHARS, DIGITS_WIDTH, text.humidity);
    const uint16_t right      = EPAPER_WIDTH - MARGIN_X;
    // Right-aligned. The scene caps the line at SCENE_COLUMNS, so it never
    // starts left of MARGIN_X.
    const uint16_t counters_x = right - strlen(text.counters) * FONT_WIDTH;

    // In layers: the pattern, a blank box under each piece of text, the text,
    // then the boxed columns inverted. Why: _spec/receiver-display.md, "The
    // Background Pattern" and "Showing a Search".
    epaperClear();
    patternDraw(patternStyle(rngSeed()), EPAPER_WIDTH, EPAPER_HEIGHT, epaperDrawLine);

    clearBox(temperature_x, TEMPERATURE_Y, TEMPERATURE_END, LARGE_HEIGHT);
    clearBox(humidity_x, TABLE_Y, HUMIDITY_END, DIGITS_HEIGHT);
    clearBox(TABLE_X, TABLE_Y, right, (SCENE_TABLE_LINES - 1) * PITCH + FONT_HEIGHT);
    clearBox(counters_x, COUNTERS_Y, right, FONT_HEIGHT);

    static const char DEGREES_C[] = {FONT_DEGREE_SIGN, 'C', '\0'};
    drawReading(temperature_x, TEMPERATURE_Y, text.temperature, FONT_LARGE, DEGREES_C);
    drawReading(humidity_x, TABLE_Y, text.humidity, FONT_DIGITS, "%");

    for (uint8_t l = 0; l < SCENE_TABLE_LINES; l++) {
        epaperDrawText(TABLE_X, TABLE_Y + l * PITCH, text.table[l], FONT_TEXT);
    }
    epaperDrawText(counters_x, COUNTERS_Y, text.counters, FONT_TEXT);

    for (uint8_t c = 0; c < UNITS_BUILT; c++) {
        if (text.boxed & (1u << c)) {
            invertColumn(c);
        }
    }

    const bool shown = epaperShow(inverted);
    if (shown) {
        inverted = !inverted;
    }
    return shown;
}
