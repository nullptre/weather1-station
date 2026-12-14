#include <Arduino.h>

#include "display.h"
#include "epaper.h"
#include "font.h"
#include "telemetry.h"

// The receiver's panel, drawn from the scene's strings: the large reading, a
// rule, the diagnostics table and the counters line. What it shows and why:
// _spec/receiver-display.md. Every string is composed and tested in scene.cpp;
// this file only places them, so how the result looks is a bench check.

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

// The top edge of each part.
static const uint16_t READING_Y  = 20;
static const uint16_t RULE_Y     = READING_Y + DIGITS_HEIGHT + 18;
static const uint16_t TABLE_Y    = RULE_Y + 2 + 14;
static const uint16_t COUNTERS_Y = TABLE_Y + (UNIT_COUNT + 2) * PITCH + LEADING;
static_assert(COUNTERS_Y + FONT_HEIGHT <= EPAPER_HEIGHT,
              "the counters line must fit below a table with every unit built");

// The reading row: digits in FONT_DIGITS, units in FONT_UNITS drawn at the
// same y, which top-aligns them (font.h). Why this size and shape:
// _spec/receiver-display.md, "How Large the Reading Is". Each value is
// right-aligned in its field, so the digits hold still as it changes; a space
// is not in the digit font and advances one digit cell. The temperature's
// field holds "-45.0", four digit cells and the point's narrow advance, and
// every temperature has its point, so its °C always ends at TEMPERATURE_END.
// The humidity's field is three digit cells, whole percent, placed so that its
// unit ends at the right margin. Each unit follows its value 4 px later.
static const uint8_t  TEMPERATURE_CHARS = 5;
static const uint8_t  HUMIDITY_CHARS    = 3;
static const uint16_t UNIT_GAP          = 4;
static const uint16_t TEMPERATURE_END   = MARGIN_X + (TEMPERATURE_CHARS - 1) * DIGITS_WIDTH +
                                          DIGITS_POINT_ADVANCE + UNIT_GAP + 2 * UNITS_WIDTH;
static const uint16_t HUMIDITY_X =
    EPAPER_WIDTH - MARGIN_X - UNITS_WIDTH - UNIT_GAP - HUMIDITY_CHARS * DIGITS_WIDTH;
static const uint16_t READING_MIN_GAP = 12;
static_assert(HUMIDITY_X >= TEMPERATURE_END + READING_MIN_GAP,
              "-45.0°C and 100% must stay READING_MIN_GAP apart on one row");

static void drawReading(uint16_t x, uint8_t chars, const char *value, const char *unit) {
    char field[8];
    snprintf(field, sizeof(field), "%*s", chars, value);
    const uint16_t end = epaperDrawText(x, READING_Y, field, FONT_DIGITS);
    epaperDrawText(end + UNIT_GAP, READING_Y, unit, FONT_UNITS);
}

// Flips on every refresh the panel takes: _spec/receiver-display.md, "The Background Alternates".
static bool inverted = false;

uint32_t displayMinRefreshS() {
    return EPAPER_MIN_REFRESH_MS / 1000;
}

bool displayShow(const SceneInput &input) {
    SceneInput in = input;
    in.rail_mv    = readVddMillivolts();
    in.usb        = usbPowered();

    SceneText text;
    sceneCompose(in, &text);

    epaperClear();

    static const char DEGREES_C[] = {FONT_DEGREE_SIGN, 'C', '\0'};
    drawReading(MARGIN_X, TEMPERATURE_CHARS, text.temperature, DEGREES_C);
    drawReading(HUMIDITY_X, HUMIDITY_CHARS, text.humidity, "%");

    epaperFillRect(MARGIN_X, RULE_Y, EPAPER_WIDTH - 2 * MARGIN_X, 2);

    uint16_t y = TABLE_Y;
    epaperDrawText(MARGIN_X, y, text.header, FONT_TEXT);
    for (uint8_t r = 0; r < text.rows; r++) {
        y += PITCH;
        epaperDrawText(MARGIN_X, y, text.row[r], FONT_TEXT);
    }
    epaperDrawText(MARGIN_X, COUNTERS_Y, text.counters, FONT_TEXT);

    const bool shown = epaperShow(inverted);
    if (shown) {
        inverted = !inverted;
    }
    return shown;
}
