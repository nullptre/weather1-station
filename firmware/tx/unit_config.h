#ifndef UNIT_CONFIG_H
#define UNIT_CONFIG_H

#include <stdint.h>

#include "cc1101.h"
#include "interval.h"

// Which unit this transmitter is: its unit ID, its interval and its output
// power. Identity is unresolved (_spec/hardware-architecture.md §20, "How a
// Transmitter Learns Which Unit It Is — Unresolved"), so until it is settled
// every unit is unit 0 on the shared interval at 0 dBm, and settling it
// replaces this one constant.
struct UnitConfig {
    uint8_t  unit_id;
    uint32_t interval_s;
    uint8_t  patable0;  // CC1101 output power, from the table in cc1101.h
};

static const UnitConfig UNIT_CONFIG = {0, CYCLE_INTERVAL_S, CC1101_PATABLE_0DBM};

#endif  // UNIT_CONFIG_H
