#ifndef SCENE_H
#define SCENE_H

#include <stddef.h>
#include <stdint.h>

#include "packet.h"
#include "units.h"

// Everything the receiver's panel says, as text: which transmitter is shown
// large, its reading, the diagnostics table and the link counters. The
// requirements are the `rx-display` capability in OpenSpec; why the panel shows
// these: _spec/receiver-display.md.
//
// Pure: it takes a snapshot and returns strings, so the host tests check every
// string the panel shows. display.cpp only places them.

// The text font's columns across the panel (font.h).
static const uint8_t SCENE_COLUMNS = 42;

// The diagnostics table, in text columns: a label, then a field per built
// transmitter and one for the receiver, each one space and 6 characters. At
// its widest values the table is exactly SCENE_TABLE_COLUMNS wide. Why these
// widths: _spec/receiver-display.md, "The Diagnostics Table".
static const uint8_t SCENE_LABEL_COLUMNS = 3;
static const uint8_t SCENE_UNIT_COLUMNS  = 7;
static const uint8_t SCENE_TABLE_COLUMNS =
    SCENE_LABEL_COLUMNS + SCENE_UNIT_COLUMNS * (UNITS_BUILT + 1);

// The table's lines: the header, then V, dBm, pkt, age and °C.
static const uint8_t SCENE_TABLE_LINES = 6;

// The degree sign's code in the fonts: font.h's FONT_DEGREE_SIGN, restated
// because font.h includes Arduino.h. display.cpp checks that the two agree.
static const char SCENE_DEGREE_SIGN = 0x7F;

// One transmitter as the panel sees it.
struct SceneUnit {
    bool     heard;      // since boot; the three below are valid only then
    Packet   packet;     // its last accepted packet
    int16_t  rssi_dbm;   // that packet's RSSI
    uint32_t age_s;      // since it was heard
    bool     searching;  // the receiver is not tracking it, heard or not
};

// Everything one scene is drawn from.
struct SceneInput {
    SceneUnit units[UNIT_COUNT];  // by unit ID; units not built are never shown
    bool      noise_valid;        // the receiver has measured its noise floor
    int16_t   noise_dbm;          // the last noise floor it measured
    uint64_t  uptime_s;
    uint16_t  rail_mv;            // the receiver's regulated 3.3 V rail
    bool      usb;                // running on USB power rather than its pack
    uint32_t  heard;              // packets accepted since boot
    uint32_t  missed;             // predicted windows that ended without their packet
    uint32_t  crc_failed;         // packets that failed the CRC
};

// The table's columns that are boxed, a bit each: bit c is the c-th built
// transmitter's column, boxed when its unit is `searching`. By column, not by
// unit ID, because display.cpp places by column
// (_spec/receiver-display.md, "Showing a Search").
static_assert(UNITS_BUILT <= 8, "SceneText::boxed has a bit per built transmitter");

// The scene as strings, each line at most SCENE_COLUMNS wide.
struct SceneText {
    int8_t  shown;           // the unit shown large, or -1 for none
    char    temperature[8];  // the large reading: "-12.3", or "--.-"
    char    humidity[4];     // "57", or "--"
    char    table[SCENE_TABLE_LINES][SCENE_COLUMNS + 1];
    uint8_t boxed;           // the table's columns that are boxed, as above
    char    counters[SCENE_COLUMNS + 1];
};

// The unit shown large: the candidate reading the lowest temperature, a tie
// going to the lower ID. A candidate is a built unit heard within the last two
// of its intervals whose last packet carried both temperature and humidity.
// -1 when there is none.
int8_t sceneSelect(const SceneInput &in);

// Every string of the scene.
void sceneCompose(const SceneInput &in, SceneText *out);

// The values, as the panel shows them (_spec/receiver-display.md,
// "Resolution" and "The Diagnostics Table"):
//
//   sceneTenths   hundredths of a degree to tenths, half away from zero, signed
//                 unless it rounds to zero: 2485 -> "+24.9", -4 -> "0.0"
//   scenePercent  hundredths of %RH clamped to 0-100, then to a whole percent,
//                 half away from zero: 5650 -> "57"
//   sceneVolts    millivolts to volts with two decimals: 4034 -> "4.03"
//   sceneAge      seconds below 2 min, minutes below 2 h, hours below 2 days,
//                 then days: 45 -> "45 s", 7199 -> "119 m"
//   sceneUptime   "<h>h<mm>m" below a day, "<d>d<hh>h" below 100 days, then
//                 "<d>d": 5h07m, 12d05h, 150d
void sceneTenths(int16_t hundredths, char *buf, size_t cap);
void scenePercent(int16_t hundredths, char *buf, size_t cap);
void sceneVolts(uint16_t mv, char *buf, size_t cap);
void sceneAge(uint32_t age_s, char *buf, size_t cap);
void sceneUptime(uint64_t uptime_s, char *buf, size_t cap);

#endif  // SCENE_H
