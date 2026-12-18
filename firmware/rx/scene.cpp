#include "scene.h"

#include <stdio.h>
#include <string.h>

// The transmitter sets the two SHT45 bits together; a packet missing either is
// shown as having neither.
static const uint8_t SHT45_VALUES = PACKET_HAS_TEMPERATURE | PACKET_HAS_HUMIDITY;

static const char NOT_SENT[] = "--";

// The table is a column per unit under the rows' labels, which carry the units.
// Each line pads its label to SCENE_LABEL_COLUMNS, then right-aligns each
// unit's value in a field of SCENE_UNIT_COLUMNS, so that the value holds still
// as it changes. A field is one space and 6 characters: "7.20" V, "-138" dBm,
// packet 999999 or "99d23h" of uptime, "999 d" of age, "+130.0" °C and the
// marked ID "<TX0". A value past 6 characters takes its field's space, and
// anything wider shifts the rest of its line. Why these caps:
// _spec/receiver-display.md, "The Diagnostics Table".
static const char        DEGREES_C[] = {SCENE_DEGREE_SIGN, 'C', '\0'};
static const char *const LABELS[SCENE_TABLE_LINES] = {"", "V", "dBm", "pkt", "age", DEGREES_C};
static const char        MARKER[] = "<";  // before the ID of the unit shown large

static bool hasSht45(const Packet &p) {
    return (p.mask & SHT45_VALUES) == SHT45_VALUES;
}

void sceneTenths(int16_t hundredths, char *buf, size_t cap) {
    const int32_t magnitude = hundredths < 0 ? -(int32_t)hundredths : hundredths;
    const int32_t tenths    = (magnitude + 5) / 10;
    const char   *sign      = tenths == 0 ? "" : hundredths < 0 ? "-" : "+";
    snprintf(buf, cap, "%s%ld.%ld", sign, (long)(tenths / 10), (long)(tenths % 10));
}

void scenePercent(int16_t hundredths, char *buf, size_t cap) {
    const int32_t clamped = hundredths < 0 ? 0 : hundredths > 10000 ? 10000 : hundredths;
    snprintf(buf, cap, "%ld", (long)((clamped + 50) / 100));
}

void sceneVolts(uint16_t mv, char *buf, size_t cap) {
    const uint32_t hundredths = ((uint32_t)mv + 5) / 10;
    snprintf(buf, cap, "%lu.%02lu", (unsigned long)(hundredths / 100),
             (unsigned long)(hundredths % 100));
}

void sceneAge(uint32_t age_s, char *buf, size_t cap) {
    if (age_s < 2 * 60) {
        snprintf(buf, cap, "%lu s", (unsigned long)age_s);
    } else if (age_s < 2 * 3600) {
        snprintf(buf, cap, "%lu m", (unsigned long)(age_s / 60));
    } else if (age_s < 2 * 86400) {
        snprintf(buf, cap, "%lu h", (unsigned long)(age_s / 3600));
    } else {
        snprintf(buf, cap, "%lu d", (unsigned long)(age_s / 86400));
    }
}

void sceneUptime(uint64_t uptime_s, char *buf, size_t cap) {
    const unsigned long days = (unsigned long)(uptime_s / 86400);
    if (days == 0) {
        snprintf(buf, cap, "%luh%02lum", (unsigned long)(uptime_s / 3600),
                 (unsigned long)(uptime_s / 60 % 60));
    } else if (days < 100) {
        snprintf(buf, cap, "%lud%02luh", days, (unsigned long)(uptime_s / 3600 % 24));
    } else {
        snprintf(buf, cap, "%lud", days);
    }
}

int8_t sceneSelect(const SceneInput &in) {
    int8_t shown = -1;
    for (uint8_t u = 0; u < UNIT_COUNT; u++) {
        const SceneUnit &s = in.units[u];
        const bool candidate = UNITS[u].built && s.heard && hasSht45(s.packet) &&
                               s.age_s < 2 * unitIntervalS(u);
        // Strictly lower, so a tie keeps the lower ID found first.
        if (candidate &&
            (shown < 0 || s.packet.temperature < in.units[shown].packet.temperature)) {
            shown = (int8_t)u;
        }
    }
    return shown;
}

// Appends one unit's column, a cell to each line of the table. A null cell adds
// nothing, so its line ends before this column.
static void appendColumn(SceneText *out, const char *const cells[SCENE_TABLE_LINES]) {
    for (uint8_t l = 0; l < SCENE_TABLE_LINES; l++) {
        if (cells[l] != nullptr) {
            char        *line = out->table[l];
            const size_t used = strlen(line);
            snprintf(line + used, sizeof(out->table[l]) - used, "%*s", SCENE_UNIT_COLUMNS,
                     cells[l]);
        }
    }
}

static void transmitterColumn(const SceneUnit &s, uint8_t unit, bool marked, SceneText *out) {
    char id[8];
    snprintf(id, sizeof(id), "%sTX%u", marked ? MARKER : "", unit);

    char volts[8], rssi[8], sequence[16], age[16], temperature[8];
    snprintf(volts, sizeof(volts), "%s", NOT_SENT);
    snprintf(rssi, sizeof(rssi), "%s", NOT_SENT);
    snprintf(sequence, sizeof(sequence), "%s", NOT_SENT);
    snprintf(age, sizeof(age), "%s", NOT_SENT);
    snprintf(temperature, sizeof(temperature), "%s", NOT_SENT);

    if (s.heard) {
        const Packet &p = s.packet;
        if (p.mask & PACKET_HAS_PACK_VOLTAGE) {
            sceneVolts(p.pack_mv, volts, sizeof(volts));
        }
        snprintf(rssi, sizeof(rssi), "%d", s.rssi_dbm);
        snprintf(sequence, sizeof(sequence), "%lu", (unsigned long)p.sequence);
        sceneAge(s.age_s, age, sizeof(age));
        if (hasSht45(p)) {
            sceneTenths(p.temperature, temperature, sizeof(temperature));
        }
    }
    const char *const cells[SCENE_TABLE_LINES] = {id, volts, rssi, sequence, age, temperature};
    appendColumn(out, cells);
}

// The receiver's column, in the same rows: its rail under V, its noise floor
// under dBm, its uptime under pkt and USB or BAT under age, with no °C.
static void receiverColumn(const SceneInput &in, SceneText *out) {
    char volts[8], noise[8], uptime[16];
    sceneVolts(in.rail_mv, volts, sizeof(volts));
    if (in.noise_valid) {
        snprintf(noise, sizeof(noise), "%d", in.noise_dbm);
    } else {
        snprintf(noise, sizeof(noise), "%s", NOT_SENT);
    }
    sceneUptime(in.uptime_s, uptime, sizeof(uptime));
    const char *const cells[SCENE_TABLE_LINES] = {"RX", volts, noise, uptime,
                                                  in.usb ? "USB" : "BAT", nullptr};
    appendColumn(out, cells);
}

void sceneCompose(const SceneInput &in, SceneText *out) {
    out->shown = sceneSelect(in);
    if (out->shown < 0) {
        snprintf(out->temperature, sizeof(out->temperature), "--.-");
        snprintf(out->humidity, sizeof(out->humidity), "--");
    } else {
        const Packet &p = in.units[out->shown].packet;
        sceneTenths(p.temperature, out->temperature, sizeof(out->temperature));
        scenePercent(p.humidity, out->humidity, sizeof(out->humidity));
    }

    for (uint8_t l = 0; l < SCENE_TABLE_LINES; l++) {
        snprintf(out->table[l], sizeof(out->table[l]), "%-*s", SCENE_LABEL_COLUMNS, LABELS[l]);
    }
    out->boxed     = 0;
    uint8_t column = 0;
    for (uint8_t u = 0; u < UNIT_COUNT; u++) {
        if (UNITS[u].built) {
            transmitterColumn(in.units[u], u, out->shown == (int8_t)u, out);
            if (in.units[u].searching) {
                out->boxed |= (uint8_t)(1u << column);
            }
            column++;
        }
    }
    receiverColumn(in, out);

    // Right-aligned on the panel, so unpadded; at seven, five and five digits
    // the line is exactly SCENE_COLUMNS wide.
    snprintf(out->counters, sizeof(out->counters), "heard %lu  missed %lu  CRC bad %lu",
             (unsigned long)in.heard, (unsigned long)in.missed,
             (unsigned long)in.crc_failed);
}
