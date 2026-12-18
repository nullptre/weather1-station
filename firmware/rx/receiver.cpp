#include "receiver.h"

#include "cc1101.h"
#include "display.h"
#include "led.h"
#include "scene.h"

static Ticks    refresh_period = 0;
static Ticks    refresh_due    = 0;
static Ticks    last_wake      = 0;
static uint64_t uptime         = 0;  // ticks, up to last_wake

// When each unit was last heard, on the uptime's scale, so that an age keeps
// growing past the 48.5-day tick wrap and a unit silent that long never looks
// recent again.
static uint64_t heard_at[UNIT_COUNT];

// Since boot, for the panel's last line.
static uint32_t total_heard  = 0;
static uint32_t total_missed = 0;
static uint32_t total_crc    = 0;

static bool    noise_valid = false;
static int16_t noise_dbm   = 0;

static bool before(Ticks a, Ticks b) {
    return (int32_t)(a - b) < 0;
}

static uint8_t count(uint8_t units) {
    uint8_t n = 0;
    for (; units != 0; units &= (uint8_t)(units - 1)) {
        n++;
    }
    return n;
}

// Every wake adds the time since the last one to the uptime. Steps are never
// more than a refresh period apart, so one difference of Ticks covers each.
static void countUptime() {
    const Ticks now = clockNow();
    uptime += (Ticks)(now - last_wake);
    last_wake = now;
}

static void sleepUntil(Ticks target) {
    clockSleepUntil(target);
    countUptime();
    watchdogFeed();
}

void receiverBegin(uint32_t refresh_period_s) {
    const Ticks now = clockNow();
    refresh_period  = refresh_period_s * TICKS_PER_SECOND;
    refresh_due     = now + refresh_period;
    last_wake       = now;
    uptime          = 0;
    total_heard = total_missed = total_crc = 0;
    noise_valid = false;
    for (uint8_t u = 0; u < UNIT_COUNT; u++) {
        heard_at[u] = 0;
    }
    trackerBegin(now);
}

uint64_t receiverUptimeTicks() {
    return uptime + (Ticks)(clockNow() - last_wake);
}

// Accept a window's packet only if it passes the CRC, decodes, and names a
// built unit; credit it to that unit whatever listen it landed in. Returns the
// unit's bit, or 0 for a packet discarded.
static uint8_t accept(const Cc1101Rx &rx, ReceiverReport *report) {
    if (!rx.crc_ok) {
        report->crc_failed++;
        total_crc++;
        return 0;
    }
    Packet packet;
    if (!packetDecode(rx.payload, rx.length, &packet)) {
        report->undecodable++;
        return 0;
    }
    if (packet.unit_id >= UNIT_COUNT || !UNITS[packet.unit_id].built) {
        report->not_built++;
        return 0;
    }

    const Arrival a = trackerHeard(rx.sync_tick, packet, rx.rssi_dbm);
    heard_at[a.unit] = uptime + (Ticks)(rx.sync_tick - last_wake);
    total_heard++;
    if (report->arrival_count < RECEIVER_MAX_ARRIVALS) {
        report->arrivals[report->arrival_count++] = {a, packet, rx.rssi_dbm, rx.sync_tick};
    }
    return (uint8_t)(1u << a.unit);
}

// The red LED through a search, flashed from inside the radio's wait for a sync
// word so that the radio never stops listening for it
// (_spec/receiver-display.md, "Showing a Search").
static Ticks flash_from = 0;  // the listen's start, which the flashes count from
static bool  flash_lit  = false;

static void searchFlash(Ticks now) {
    const bool lit = (Ticks)(now - flash_from) % RECEIVER_FLASH_PERIOD < RECEIVER_FLASH_LIT;
    if (lit != flash_lit) {
        ledSet(lit, false, false);
        flash_lit = lit;
    }
}

static void flashOff() {
    if (flash_lit) {
        ledSet(false, false, false);
        flash_lit = false;
    }
}

// The radio returns at the first sync word of any packet, so a listen re-arms
// it until its end or until every unit it waits for is heard
// (_spec/arrival-tracking.md, "When a Listen Ends").
static void listen(const Listen &l, ReceiverReport *report) {
    report->listen  = l;
    uint8_t waiting = l.waits;
    flash_from      = l.start;

    while (waiting != 0 && before(clockNow(), l.end)) {
        Cc1101Rx   rx;
        const bool woke = cc1101ReceiveWindow(l.end, &rx, l.searches ? searchFlash : nullptr);
        // Off whenever the radio returns, before anything that can sleep; the
        // next call lights it again if a flash is still due.
        flashOff();
        if (!woke) {
            report->radio_failed = true;
            clockSleepUntil(l.end);
            break;
        }
        if (rx.noise_valid) {
            noise_valid = true;
            noise_dbm   = rx.noise_dbm;
        }
        if (rx.packet) {
            const uint8_t unit = accept(rx, report);
            report->heard |= unit;
            waiting &= (uint8_t)~unit;
        }
    }

    report->ended       = clockNow();
    report->missed      = trackerListenEnded(l, report->heard, report->ended);
    report->noise_valid = noise_valid;
    report->noise_dbm   = noise_dbm;
    total_missed += count(report->missed);
}

static void refresh(ReceiverReport *report) {
    const uint64_t now_up = receiverUptimeTicks();

    SceneInput in = {};
    for (uint8_t u = 0; u < UNIT_COUNT; u++) {
        if (!UNITS[u].built) {
            continue;
        }
        const UnitTrack &t = trackerUnit(u);
        // Its column is boxed: _spec/receiver-display.md, "Showing a Search".
        in.units[u].searching = t.state != UNIT_TRACKING;
        if (t.heard) {
            in.units[u].heard    = true;
            in.units[u].packet   = t.packet;
            in.units[u].rssi_dbm = t.rssi_dbm;
            in.units[u].age_s    = (uint32_t)((now_up - heard_at[u]) / TICKS_PER_SECOND);
        }
    }
    in.noise_valid = noise_valid;
    in.noise_dbm   = noise_dbm;
    in.uptime_s    = now_up / TICKS_PER_SECOND;
    in.heard       = total_heard;
    in.missed      = total_missed;
    in.crc_failed  = total_crc;

    report->refreshed     = true;
    report->refresh_start = clockNow();
    report->refresh_ok    = displayShow(in);
    report->refresh_end   = clockNow();

    // From the end: the panel driver measures its minimum from when the last
    // refresh finished, and would decline one due a refresh's length too soon.
    refresh_due = report->refresh_end + refresh_period;
}

ReceiverReport receiverStep() {
    ReceiverReport report = {};
    countUptime();

    const Ticks now = clockNow();
    report.passed   = trackerMissPassed(now);
    total_missed += count(report.passed);

    // A refresh goes first only if it can start with the gap clear before the
    // next listen, counted from when it would actually start. A listen always
    // runs to its end within this step, so a refresh never lands in a search.
    const Listen next       = trackerNextListen(now);
    const Ticks  refresh_at = before(refresh_due, now) ? now : refresh_due;
    if ((int32_t)(next.start - refresh_at) >= (int32_t)RECEIVER_REFRESH_GAP) {
        sleepUntil(refresh_at);
        refresh(&report);
    } else {
        sleepUntil(next.start);
        listen(next, &report);
    }

    watchdogFeed();
    return report;
}
