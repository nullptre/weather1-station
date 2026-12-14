#ifndef TRACKER_H
#define TRACKER_H

#include <stdint.h>

#include "clock.h"
#include "packet.h"
#include "units.h"

// Where the receiver expects each built transmitter to speak next, and what it
// does when one goes quiet. The requirements are the `rx-cycle` capability in
// OpenSpec; why it predicts from the nominal interval with a fixed guard:
// _spec/arrival-tracking.md, "The First Tracker".
//
// Pure: it takes ticks and accepted packets and plans listens, so the host
// tests run it as the board does. Every instant is a tick count compared by
// signed difference, so the plan holds across the 48.5-day wrap.

// The guard either side of a predicted arrival, widened by one guard per
// packet missed: 100 ms, rounded up to a whole tick
// (_spec/arrival-tracking.md, "The First Tracker").
static const uint32_t TRACKER_GUARD_MS = 100;
static const Ticks    TRACKER_GUARD =
    (TRACKER_GUARD_MS * TICKS_PER_SECOND + 999) / 1000;

// Windows in a row that end without a unit's packet before it is searched for,
// and the wait after each failed search: the first, the second, then every one
// after (_spec/arrival-tracking.md, "Missing, Searching, Backing Off").
static const uint8_t  TRACKER_MISSES_BEFORE_SEARCH = 3;
static const uint32_t TRACKER_BACKOFF_S[] = {3600, 4 * 3600, 24 * 3600};
static const uint8_t  TRACKER_BACKOFF_STEPS =
    sizeof(TRACKER_BACKOFF_S) / sizeof(TRACKER_BACKOFF_S[0]);

// Listens name units by bit: bit n is unit n.
static_assert(UNIT_COUNT <= 8, "a listen's unit masks are 8 bits wide");

enum UnitState : uint8_t {
    UNIT_SEARCHING,  // a search is due: at boot, or after its third miss
    UNIT_TRACKING,   // listened for in a window around its predicted arrival
    UNIT_LOST,       // a search failed; searched again, as SEARCHING is, at search_due
};

// One built unit, as the tracker knows it. Rows not built are never touched.
struct UnitTrack {
    UnitState state;
    uint8_t   misses;           // k: windows in a row that ended without it
    uint8_t   failed_searches;  // since it was last heard; picks the next backoff
    Ticks     search_due;       // SEARCHING or LOST: when its search starts
    bool      heard;            // heard since boot; the three below are valid
    Ticks     arrival;          // its last arrival: the sync word's tick
    Packet    packet;           // its last accepted packet
    int16_t   rssi_dbm;         // and that packet's RSSI
};

// One continuous listen: a unit's window, a search, or several of them merged.
struct Listen {
    Ticks   start;
    Ticks   end;
    uint8_t waits;     // the units it waits for; it ends early once all are heard
    uint8_t searches;  // of those, the ones it searches for
};

// What one accepted packet did to its unit.
struct Arrival {
    uint8_t   unit;
    UnitState was;        // its state before the packet
    bool      in_window;  // it landed in its unit's own predicted window
    int32_t   residual;   // arrival - prediction, in ticks; valid with in_window
    bool      rebooted;   // its sequence number fell
};

// Forget everything and put every built unit in SEARCHING, its search due at
// `now`. Call once, at boot.
void trackerBegin(Ticks now);

// A unit's current state. Valid for built units only.
const UnitTrack &trackerUnit(uint8_t unit);

// Count, as a miss, every tracked unit's window that has wholly passed by
// `now` without being listened to — after a refresh that ran long — so the next
// plan starts from a window still ahead. Returns the units that missed one.
uint8_t trackerMissPassed(Ticks now);

// The next listen: the earliest start among the tracked units' windows and the
// units' searches, with every other one that starts before its end folded in.
// A search starts at its due tick, or at `now` if that has passed, and lasts
// the unit's interval plus two guards.
Listen trackerNextListen(Ticks now);

// An accepted packet, arrived at `arrival`, from the built unit it names,
// whichever listen it landed in: that unit is tracked from this arrival.
Arrival trackerHeard(Ticks arrival, const Packet &packet, int16_t rssi_dbm);

// A listen ended at `now` having heard the units in `heard`. Each tracked unit
// it waited for and did not hear has missed a window — at the third in a row
// its search is due at once — and each unit it searched for and did not hear
// waits out its next backoff. Returns the tracked units that missed.
uint8_t trackerListenEnded(const Listen &listen, uint8_t heard, Ticks now);

#endif  // TRACKER_H
