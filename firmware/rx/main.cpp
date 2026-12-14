#include <Arduino.h>
#include <Adafruit_TinyUSB.h>

#include "cc1101.h"
#include "clock.h"
#include "epaper.h"
#include "flash.h"
#include "interval.h"
#include "packet.h"
#include "receiver.h"
#include "sense.h"
#include "telemetry.h"
#include "tracker.h"
#include "units.h"

// The production receiver: boot once, then one step at a time — a listen or a
// panel refresh — for as long as the cells last. What it must do is the
// `rx-cycle` and `rx-display` capabilities in OpenSpec; why it tracks as it
// does: _spec/arrival-tracking.md, "The First Tracker".
//
// There is no I2C bus here and there must not be: D5 carries the panel's DC
// line (_spec/receiver-wiring.md, "Gotchas").

// Long enough for a serial monitor to attach after a reset, so the boot log is
// not lost.
static const uint32_t SERIAL_WAIT_MS = 5000;

// Active LOW. digitalWrite() rather than analogWrite(), which would leave the
// PWM peripheral running
// (_spec/lessons-learned/power-budget-and-onboard-telemetry.md §2).
static void setLed(bool red, bool green, bool blue) {
    digitalWrite(LED_RED, red ? LOW : HIGH);
    digitalWrite(LED_GREEN, green ? LOW : HIGH);
    digitalWrite(LED_BLUE, blue ? LOW : HIGH);
}

// Green for ~100 ms after every step, a listen or a refresh, to show the
// receiver is running. Cut short at the next listen's start, so a blink never
// opens a window late (_spec/arrival-tracking.md, "The First Tracker").
static const Ticks BLINK_TICKS = 100 * TICKS_PER_SECOND / 1000;

static void blink() {
    const Ticks now  = clockNow();
    const Ticks next = trackerNextListen(now).start;
    setLed(false, true, false);
    clockSleepUntil((int32_t)(next - now) < (int32_t)BLINK_TICKS ? next : now + BLINK_TICKS);
    setLed(false, false, false);
}

void setup() {
    // The IMU and microphone rails float until this runs (sense.h), so it goes
    // first. Then blue for as long as setup() runs.
    senseChipsPowerOff();
    setLed(false, false, true);

    // Wait for a serial monitor only where one can attach.
    while (usbPowered() && !Serial && millis() < SERIAL_WAIT_MS) {
        delay(10);
    }

    Serial.println("Weather station receiver starting");
    senseChipsReport();
    telemetryBegin();  // prints the reset reason the core latched

    flashBegin();
    flashSleep();
    Serial.println("QSPI flash: in deep power-down until the next boot");

    // The radio before the panel: it leaves its CSN parked high, deselected,
    // before the panel drives the clock and data lines they share (epaper.h).
    cc1101Begin();
    epaperBegin();

    static_assert(RECEIVER_REFRESH_PERIOD_S * 1000 >= EPAPER_MIN_REFRESH_MS,
                  "RECEIVER_REFRESH_PERIOD_S is below the panel's minimum, EPAPER_MIN_REFRESH_MS");
    watchdogStart(RECEIVER_REFRESH_PERIOD_S);
    receiverBegin(RECEIVER_REFRESH_PERIOD_S);

    Serial.printf("Receiver: cycle interval %lu s, guard %lu ms (%lu ticks), panel "
                  "refreshed every %lu s, watchdog %lu s; searching for every built "
                  "unit now:",
                  (unsigned long)CYCLE_INTERVAL_S, (unsigned long)TRACKER_GUARD_MS,
                  (unsigned long)TRACKER_GUARD, (unsigned long)RECEIVER_REFRESH_PERIOD_S,
                  (unsigned long)(2 * RECEIVER_REFRESH_PERIOD_S));
    for (uint8_t u = 0; u < UNIT_COUNT; u++) {
        if (UNITS[u].built) {
            Serial.printf(" %u (%s, %lu s)", u, UNITS[u].name,
                          (unsigned long)unitIntervalS(u));
        }
    }
    Serial.println();

    setLed(false, false, false);
}

// --- The log --------------------------------------------------------------------
//
// Printed after each step, never inside a listen (_spec/arrival-tracking.md,
// "When a Listen Ends"). Ticks are 1/1024 s.

// Names for the codes packet.h defines, which stays their only definition.
static const char *resetName(uint8_t reason) {
    switch (reason) {
        case PACKET_RESET_POWER_ON: return "power-on";
        case PACKET_RESET_PIN:      return "pin";
        case PACKET_RESET_WATCHDOG: return "watchdog";
        case PACKET_RESET_SOFTWARE: return "software";
        case PACKET_RESET_LOCKUP:   return "lockup";
        case PACKET_RESET_OTHER:    return "other";
        default:                    return "unknown";
    }
}

// Hundredths as a decimal, sign included: -5 prints as -0.05.
static void printHundredths(int16_t value) {
    const int32_t magnitude = value < 0 ? -(int32_t)value : value;
    Serial.printf("%s%ld.%02ld", value < 0 ? "-" : "", (long)(magnitude / 100),
                  (long)(magnitude % 100));
}

static void printUnits(uint8_t units) {
    if (units == 0) {
        Serial.print(" none");
    }
    for (uint8_t u = 0; u < UNIT_COUNT; u++) {
        if (units & (1u << u)) {
            Serial.printf(" %u", u);
        }
    }
}

static void printArrival(const ReceiverArrival &a) {
    const Packet &p = a.packet;
    Serial.printf("unit %u packet %lu at tick %lu: ", p.unit_id,
                  (unsigned long)p.sequence, (unsigned long)a.tick);
    if (p.mask & PACKET_HAS_TEMPERATURE) {
        printHundredths(p.temperature);
        Serial.print(" C, ");
    }
    if (p.mask & PACKET_HAS_HUMIDITY) {
        printHundredths(p.humidity);
        Serial.print(" %RH, ");
    }
    if (p.mask & PACKET_HAS_PACK_VOLTAGE) {
        Serial.printf("pack %u mV, ", p.pack_mv);
    }
    Serial.printf("RSSI %d dBm", a.rssi_dbm);
    if (a.arrival.in_window) {
        Serial.printf(", residual %+ld ticks", (long)a.arrival.residual);
    } else if (a.arrival.was == UNIT_TRACKING) {
        Serial.print(", outside its window");
    } else {
        Serial.print(a.arrival.was == UNIT_LOST ? ", found while lost" : ", found by search");
    }
    Serial.println();
    if (a.arrival.rebooted) {
        Serial.printf("unit %u rebooted: sequence fell to %lu, reset reason %s\n",
                      p.unit_id, (unsigned long)p.sequence, resetName(p.reset_reason));
    }
}

// A window that ended without its unit's packet, and what that did.
static void printMiss(uint8_t unit, const char *how) {
    const UnitTrack &t = trackerUnit(unit);
    if (t.state == UNIT_SEARCHING) {
        Serial.printf("unit %u: window %s, miss %u in a row: searching now\n", unit, how,
                      t.misses);
    } else {
        Serial.printf("unit %u: window %s, miss %u in a row\n", unit, how, t.misses);
    }
}

static void printListen(const ReceiverReport &r) {
    const Listen &l = r.listen;
    if (r.radio_failed) {
        Serial.printf("listen ticks %lu-%lu: %s, slept through it\n",
                      (unsigned long)l.start, (unsigned long)l.end,
                      cc1101Present() ? "CC1101 did not wake" : "no radio");
    }
    for (uint8_t i = 0; i < r.arrival_count; i++) {
        printArrival(r.arrivals[i]);
    }
    if (r.crc_failed || r.undecodable || r.not_built) {
        Serial.printf("discarded: %u CRC failed, %u not a known packet version, %u not "
                      "a built unit\n",
                      r.crc_failed, r.undecodable, r.not_built);
    }
    for (uint8_t u = 0; u < UNIT_COUNT; u++) {
        if (r.missed & (1u << u)) {
            printMiss(u, "ended empty");
        }
    }
    if (l.searches) {
        const uint8_t found = l.searches & r.heard;
        Serial.printf("search ticks %lu-%lu (%lu s) for", (unsigned long)l.start,
                      (unsigned long)r.ended,
                      (unsigned long)((Ticks)(r.ended - l.start) / TICKS_PER_SECOND));
        printUnits(l.searches);
        Serial.print(": found");
        printUnits(found);
        for (uint8_t u = 0; u < UNIT_COUNT; u++) {
            if ((l.searches & ~found) & (1u << u)) {
                const Ticks due = trackerUnit(u).search_due;
                Serial.printf("; unit %u not found, next search in %lu s at tick %lu", u,
                              (unsigned long)((Ticks)(due - r.ended) / TICKS_PER_SECOND),
                              (unsigned long)due);
            }
        }
        Serial.println();
    }
}

static void printRefresh(const ReceiverReport &r) {
    const Ticks next = trackerNextListen(clockNow()).start;
    Serial.printf("refresh at tick %lu: %s in %lu ms; next listen at tick %lu, %ld ms "
                  "after the refresh started\n",
                  (unsigned long)r.refresh_start, r.refresh_ok ? "shown" : "NOT shown",
                  (unsigned long)((Ticks)(r.refresh_end - r.refresh_start) * 1000 /
                                  TICKS_PER_SECOND),
                  (unsigned long)next,
                  (long)((int32_t)(next - r.refresh_start) * 1000 / (int32_t)TICKS_PER_SECOND));
}

void loop() {
    const ReceiverReport r = receiverStep();
    for (uint8_t u = 0; u < UNIT_COUNT; u++) {
        if (r.passed & (1u << u)) {
            printMiss(u, "passed during a refresh");
        }
    }
    if (r.refreshed) {
        printRefresh(r);
    } else {
        printListen(r);
    }
    blink();
}
