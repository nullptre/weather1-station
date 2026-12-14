#ifndef UNIT_CONFIG_H
#define UNIT_CONFIG_H

#include <stdint.h>

#include "units.h"

// Which unit this transmitter is: its row in the unit table, units.h. Set it to
// the unit being flashed before each upload, and back to 0 after, so a clean
// checkout builds unit 0 (_spec/hardware-architecture.md §20, "How a
// Transmitter Learns Which Unit It Is").
static const uint8_t UNIT_ID = 0;

static_assert(UNIT_ID < UNIT_COUNT, "UNIT_ID has no row in the unit table, units.h");

#endif  // UNIT_CONFIG_H
