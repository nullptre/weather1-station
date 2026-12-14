#include "tracker.h"

static UnitTrack units[UNIT_COUNT];

// a is earlier than b. Instants the tracker compares are never more than a few
// days apart, so the signed difference orders them across the wrap.
static bool before(Ticks a, Ticks b) {
    return (int32_t)(a - b) < 0;
}

static Ticks intervalTicks(uint8_t unit) {
    return unitIntervalS(unit) * TICKS_PER_SECOND;
}

// P = A + (k+1) × interval, and the window P ± (k+1) × guard
// (_spec/arrival-tracking.md, "The First Tracker").
static Ticks predicted(uint8_t unit) {
    const UnitTrack &t = units[unit];
    return t.arrival + (Ticks)(t.misses + 1) * intervalTicks(unit);
}

static Ticks halfWidth(uint8_t unit) {
    return (Ticks)(units[unit].misses + 1) * TRACKER_GUARD;
}

static Ticks windowEnd(uint8_t unit) {
    return predicted(unit) + halfWidth(unit);
}

static void miss(uint8_t unit, Ticks now) {
    UnitTrack &t = units[unit];
    t.misses++;
    if (t.misses >= TRACKER_MISSES_BEFORE_SEARCH) {
        t.state      = UNIT_SEARCHING;
        t.search_due = now;
    }
}

void trackerBegin(Ticks now) {
    for (uint8_t u = 0; u < UNIT_COUNT; u++) {
        units[u]            = UnitTrack();
        units[u].state      = UNIT_SEARCHING;
        units[u].search_due = now;
    }
}

const UnitTrack &trackerUnit(uint8_t unit) {
    return units[unit];
}

// A loop, because a window an interval later can have passed too; in practice
// only a refresh that runs to its timeout gets here, and it is shorter than any
// interval.
uint8_t trackerMissPassed(Ticks now) {
    uint8_t missed = 0;
    for (uint8_t u = 0; u < UNIT_COUNT; u++) {
        if (!UNITS[u].built) {
            continue;
        }
        while (units[u].state == UNIT_TRACKING && !before(now, windowEnd(u))) {
            miss(u, now);
            missed |= (uint8_t)(1u << u);
        }
    }
    return missed;
}

Listen trackerNextListen(Ticks now) {
    struct Candidate {
        Ticks start;
        Ticks end;
        bool  search;
        bool  folded;
    };
    Candidate c[UNIT_COUNT] = {};

    int8_t first = -1;
    for (uint8_t u = 0; u < UNIT_COUNT; u++) {
        if (!UNITS[u].built) {
            c[u].folded = true;  // never a candidate
            continue;
        }
        const UnitTrack &t = units[u];
        if (t.state == UNIT_TRACKING) {
            c[u].start = predicted(u) - halfWidth(u);
            c[u].end   = predicted(u) + halfWidth(u);
        } else {
            c[u].search = true;
            c[u].start  = before(t.search_due, now) ? now : t.search_due;
            c[u].end    = c[u].start + intervalTicks(u) + 2 * TRACKER_GUARD;
        }
        if (first < 0 || before(c[u].start, c[first].start)) {
            first = (int8_t)u;
        }
    }

    Listen listen = {};
    if (first < 0) {
        return listen;
    }

    // Fold in every listen that starts before the current end, until none
    // does: folding one can lengthen the listen enough to reach the next.
    listen.start = c[first].start;
    listen.end   = c[first].end;
    for (bool folded = true; folded;) {
        folded = false;
        for (uint8_t u = 0; u < UNIT_COUNT; u++) {
            if (c[u].folded || ((int8_t)u != first && !before(c[u].start, listen.end))) {
                continue;
            }
            c[u].folded = true;
            folded      = true;
            if (before(listen.end, c[u].end)) {
                listen.end = c[u].end;
            }
            listen.waits |= (uint8_t)(1u << u);
            if (c[u].search) {
                listen.searches |= (uint8_t)(1u << u);
            }
        }
    }
    return listen;
}

Arrival trackerHeard(Ticks arrival, const Packet &packet, int16_t rssi_dbm) {
    const uint8_t u = packet.unit_id;
    UnitTrack    &t = units[u];

    Arrival a = {};
    a.unit    = u;
    a.was     = t.state;
    if (t.state == UNIT_TRACKING) {
        const int32_t residual = (int32_t)(arrival - predicted(u));
        const int32_t half     = (int32_t)halfWidth(u);
        a.in_window = residual >= -half && residual <= half;
        a.residual  = a.in_window ? residual : 0;
    }
    a.rebooted = t.heard && packet.sequence < t.packet.sequence;

    t.state           = UNIT_TRACKING;
    t.misses          = 0;
    t.failed_searches = 0;
    t.heard           = true;
    t.arrival         = arrival;
    t.packet          = packet;
    t.rssi_dbm        = rssi_dbm;
    return a;
}

uint8_t trackerListenEnded(const Listen &listen, uint8_t heard, Ticks now) {
    uint8_t missed = 0;
    for (uint8_t u = 0; u < UNIT_COUNT; u++) {
        const uint8_t bit = (uint8_t)(1u << u);
        if (!(listen.waits & bit) || (heard & bit)) {
            continue;
        }
        UnitTrack &t = units[u];
        if (listen.searches & bit) {
            t.state      = UNIT_LOST;
            t.search_due = now + TRACKER_BACKOFF_S[t.failed_searches] * TICKS_PER_SECOND;
            if (t.failed_searches + 1 < TRACKER_BACKOFF_STEPS) {
                t.failed_searches++;
            }
        } else if (t.state == UNIT_TRACKING) {
            miss(u, now);
            missed |= bit;
        }
    }
    return missed;
}
