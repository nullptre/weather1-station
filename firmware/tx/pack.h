#ifndef PACK_H
#define PACK_H

#include <stdint.h>

// Battery pack voltage, measured ahead of the regulator through the 1:2
// divider on D1 / AIN1 (_spec/transmitter-wiring.md, "Pack Voltage Sense").
//
// This is the reading the on-board telemetry cannot give: readVddMillivolts()
// sees the regulated 3V3 rail, which stays flat until the pack is nearly gone.
// This one sees what the cells themselves are doing.
//
// Transmitter-only hardware. On a receiver D1 is the e-paper's RST line
// (_spec/receiver-wiring.md), so this module sits beside the SHT45 driver
// rather than in firmware/shared.
//
// It reads through the SAADC exactly as telemetryBegin() leaves it configured
// (12 bits, 3.6 V full scale, 16x oversampling), so call that first.
//
// No Arduino types here: the transmitter's cycle includes this header, and the
// host tests link a fake behind it (_spec/hardware-architecture.md §21).

// A three-cell pack reads well above a volt even when exhausted, so a lower
// reading is a board with nothing on its divider, or no divider at all, and
// its packets leave the pack voltage out (_spec/hardware-architecture.md §20).
static const uint16_t PACK_ABSENT_BELOW_MV = 1000;

// Below this the boot indication flashes red rather than blue. A chosen figure,
// not a limit of the circuit (_spec/hardware-architecture.md §19, "The Cycle in
// Firmware").
static const uint16_t PACK_LOW_BELOW_MV = 3200;

// Print the pack voltage once, as part of the boot summary.
void packBegin();

// Pack voltage, in millivolts. Prints nothing. Reads 0 with a divider but no
// pack: the lower resistor then holds D1 at ground.
uint16_t packReadMillivolts();

#endif  // PACK_H
