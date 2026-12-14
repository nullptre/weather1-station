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
// string the panel shows. Only the drawing, in display.cpp, is left to the
// bench.

// The text font's columns across the panel (font.h).
static const uint8_t SCENE_COLUMNS = 42;

// A marked table row at the columns' caps is exactly this wide (scene.cpp).
static const uint8_t SCENE_TABLE_COLUMNS = 36;

// The degree sign's code in the fonts: font.h's FONT_DEGREE_SIGN, restated
// because font.h includes Arduino.h. display.cpp checks that the two agree.
static const char SCENE_DEGREE_SIGN = 0x7F;

// One transmitter as the panel sees it.
struct SceneUnit {
    bool     heard;     // since boot; the rest is valid only then
    Packet   packet;    // its last accepted packet
    int16_t  rssi_dbm;  // that packet's RSSI
    uint32_t age_s;     // since it was heard
};

// Everything one scene is drawn from.
struct SceneInput {
    SceneUnit units[UNIT_COUNT];  // by unit ID; rows not built are never shown
    bool      noise_valid;        // the receiver has measured its noise floor
    int16_t   noise_dbm;          // the last noise floor it measured
    uint64_t  uptime_s;
    uint16_t  rail_mv;            // the receiver's regulated 3.3 V rail
    bool      usb;                // running on USB power rather than its pack
    uint32_t  heard;              // packets accepted since boot
    uint32_t  missed;             // predicted windows that ended without their packet
    uint32_t  crc_failed;         // packets that failed the CRC
};

// The scene as strings, each line at most SCENE_COLUMNS wide.
struct SceneText {
    int8_t  shown;           // the unit shown large, or -1 for none
    char    temperature[8];  // the large reading: "-12.3", or "--.-"
    char    humidity[4];     // "57", or "--"
    char    header[SCENE_COLUMNS + 1];
    uint8_t rows;            // lines in row[]: each built transmitter, then the receiver
    char    row[UNIT_COUNT + 1][SCENE_COLUMNS + 1];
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
//   sceneTenths   hundredths of a degree to tenths, half away from zero, with
//                 no minus sign on a value that rounds to zero: 2485 -> "24.9"
//   scenePercent  hundredths of %RH clamped to 0-100, then to a whole percent,
//                 half away from zero: 5650 -> "57"
//   sceneVolts    millivolts to volts with two decimals: 4034 -> "4.03"
//   sceneAge      seconds below 2 min, minutes below 2 h, hours below 2 days,
//                 then days: 45 -> "45 s", 7199 -> "119 m"
//   sceneUptime   "<h>h <mm>m" below a day, then "<d>d <hh>h"
void sceneTenths(int16_t hundredths, char *buf, size_t cap);
void scenePercent(int16_t hundredths, char *buf, size_t cap);
void sceneVolts(uint16_t mv, char *buf, size_t cap);
void sceneAge(uint32_t age_s, char *buf, size_t cap);
void sceneUptime(uint64_t uptime_s, char *buf, size_t cap);

#endif  // SCENE_H
