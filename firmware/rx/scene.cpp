#include "scene.h"

#include <stdio.h>

// The transmitter sets the two SHT45 bits together; a packet missing either is
// shown as having neither.
static const uint8_t SHT45_VALUES = PACKET_HAS_TEMPERATURE | PACKET_HAS_HUMIDITY;

static const char NOT_SENT[] = "--";

// The table's columns, right-aligned in these widths, so that each value holds
// still as it changes. Units sit in the header rather than in the rows. At the
// widest value each field can carry — "65.54" V, "-138" dBm, an 8-digit packet
// number (95 years at the bench's 30 s), "49710 d", "-327.7" — a marked row is
// exactly SCENE_COLUMNS wide, and the receiver's uptime keeps a space before
// it up to "9999d 23h", 27 years.
#define COLUMNS_FORMAT "%-3s%6s%6s%10s%8s"  // label, V, dBm, packet, age
#define ROW_FORMAT COLUMNS_FORMAT "%7s"      // and the transmitter's °C
static const char MARKER[] = " <";

static bool hasSht45(const Packet &p) {
    return (p.mask & SHT45_VALUES) == SHT45_VALUES;
}

void sceneTenths(int16_t hundredths, char *buf, size_t cap) {
    const int32_t magnitude = hundredths < 0 ? -(int32_t)hundredths : hundredths;
    const int32_t tenths    = (magnitude + 5) / 10;
    snprintf(buf, cap, "%s%ld.%ld", hundredths < 0 && tenths != 0 ? "-" : "",
             (long)(tenths / 10), (long)(tenths % 10));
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
    if (uptime_s < 86400) {
        snprintf(buf, cap, "%luh %02lum", (unsigned long)(uptime_s / 3600),
                 (unsigned long)(uptime_s / 60 % 60));
    } else {
        snprintf(buf, cap, "%lud %02luh", (unsigned long)(uptime_s / 86400),
                 (unsigned long)(uptime_s / 3600 % 24));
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

static void transmitterRow(const SceneUnit &s, uint8_t unit, bool marked, char *line) {
    char label[8];
    snprintf(label, sizeof(label), "TX%u", unit);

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
    snprintf(line, SCENE_COLUMNS + 1, ROW_FORMAT "%s", label, volts, rssi, sequence,
             age, temperature, marked ? MARKER : "");
}

// The receiver's row, under the same labels: its rail under V, its noise floor
// under dBm, its uptime under packet and USB or BAT under age.
static void receiverRow(const SceneInput &in, char *line) {
    char volts[8], noise[8], uptime[16];
    sceneVolts(in.rail_mv, volts, sizeof(volts));
    if (in.noise_valid) {
        snprintf(noise, sizeof(noise), "%d", in.noise_dbm);
    } else {
        snprintf(noise, sizeof(noise), "%s", NOT_SENT);
    }
    sceneUptime(in.uptime_s, uptime, sizeof(uptime));
    snprintf(line, SCENE_COLUMNS + 1, COLUMNS_FORMAT, "RX", volts, noise, uptime,
             in.usb ? "USB" : "BAT");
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

    const char degrees_c[] = {SCENE_DEGREE_SIGN, 'C', '\0'};
    snprintf(out->header, sizeof(out->header), ROW_FORMAT, "", "V", "dBm", "packet",
             "age", degrees_c);

    out->rows = 0;
    for (uint8_t u = 0; u < UNIT_COUNT; u++) {
        if (UNITS[u].built) {
            transmitterRow(in.units[u], u, out->shown == (int8_t)u, out->row[out->rows++]);
        }
    }
    receiverRow(in, out->row[out->rows++]);

    // Padded so the labels hold still as the counts grow; at seven, six and
    // six digits the line is exactly SCENE_COLUMNS wide.
    snprintf(out->counters, sizeof(out->counters), "heard %-7lu missed %-6lu CRC bad %lu",
             (unsigned long)in.heard, (unsigned long)in.missed,
             (unsigned long)in.crc_failed);
}
