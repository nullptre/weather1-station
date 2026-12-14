#include <Arduino.h>

#include "display.h"
#include "epaper.h"
#include "font.h"
#include "telemetry.h"

// The receiver's panel, drawn from the scene's strings: the large reading, the
// diagnostics table and the counters line. What it shows and why:
// _spec/receiver-display.md. Every string is composed and tested in scene.cpp;
// this file only places them.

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

// The reading sits at the top; the table and the counters at the bottom, laid
// out up from it: _spec/receiver-display.md, "The Diagnostics Table". The
// counters' last ink row, the cell's row 14, is MARGIN_X above the bottom edge.
static const uint16_t READING_Y  = 20;
static const uint16_t COUNTERS_Y = EPAPER_HEIGHT - MARGIN_X - (FONT_HEIGHT - 1);

// The table's header, for a table of `rows` rows: one PITCH between its lines,
// and PITCH + LEADING from its last row to the counters.
static constexpr int tableY(int rows) {
    return COUNTERS_Y - LEADING - (rows + 1) * PITCH;
}

// The table's lines share one left edge, so that a marked row at the columns'
// caps ends at the right margin.
static const uint16_t TABLE_X = EPAPER_WIDTH - MARGIN_X - SCENE_TABLE_COLUMNS * FONT_WIDTH;
static_assert(TABLE_X >= MARGIN_X, "the table must fit between the margins");

// With every unit built, the table grows up to this far below the reading.
static const uint16_t READING_BOX_BOTTOM = READING_Y + DIGITS_HEIGHT + BOX_MARGIN;
static const uint16_t TABLE_MIN_GAP      = 14;
static_assert(tableY(UNIT_COUNT + 1) - BOX_MARGIN >= READING_BOX_BOTTOM + TABLE_MIN_GAP,
              "with every unit built, the table's box must stay TABLE_MIN_GAP below the reading's");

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

    uint16_t y = tableY(text.rows);
    epaperDrawText(TABLE_X, y, text.header, FONT_TEXT);
    for (uint8_t r = 0; r < text.rows; r++) {
        y += PITCH;
        epaperDrawText(TABLE_X, y, text.row[r], FONT_TEXT);
    }
    // Right-aligned. The scene caps the line at SCENE_COLUMNS, so it never
    // starts left of MARGIN_X.
    const uint16_t counters_x = EPAPER_WIDTH - MARGIN_X - strlen(text.counters) * FONT_WIDTH;
    epaperDrawText(counters_x, COUNTERS_Y, text.counters, FONT_TEXT);

    const bool shown = epaperShow(inverted);
    if (shown) {
        inverted = !inverted;
    }
    return shown;
}
