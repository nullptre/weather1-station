#ifndef UNITS_H
#define UNITS_H

#include <stdint.h>

#include "cc1101.h"
#include "interval.h"

// One transmitter, as every firmware knows it.
struct Unit {
    const char *name;
    uint8_t     patable0;  // CC1101 output power, from the table in cc1101.h
    bool        built;     // false for a unit planned but not built
};

// Every transmitter in the system, one row each. A unit's ID is its row's
// index, so rows are only ever appended: moving or deleting one renumbers a
// unit. Why: _spec/hardware-architecture.md §20, "How a Transmitter Learns
// Which Unit It Is"; the intervals: §19, "Transmission Intervals".
static constexpr Unit UNITS[] = {
    {"Outdoor 1", CC1101_PATABLE_10DBM, true},
    {"Outdoor 2", CC1101_PATABLE_10DBM, false},
    {"Indoor",    CC1101_PATABLE_0DBM, false},
};

static const uint8_t UNIT_COUNT = sizeof(UNITS) / sizeof(UNITS[0]);

// The built units from `first` on, counted at compile time.
constexpr uint8_t unitsBuiltFrom(uint8_t first) {
    return first == UNIT_COUNT ? 0 : (UNITS[first].built ? 1 : 0) + unitsBuiltFrom(first + 1);
}

// The receiver's layout is checked against this count.
static constexpr uint8_t UNITS_BUILT = unitsBuiltFrom(0);

// A unit's interval, in seconds: the cycle interval plus its unit ID.
constexpr uint32_t unitIntervalS(uint8_t unit_id) {
    return CYCLE_INTERVAL_S + unit_id;
}

#endif  // UNITS_H
