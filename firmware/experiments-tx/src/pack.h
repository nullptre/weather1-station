#ifndef PACK_H
#define PACK_H

#include <Arduino.h>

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

// Print the pack voltage once, as part of the boot summary.
void packBegin();

// Pack voltage, in millivolts. Reads 0 with no pack on the divider: the lower
// resistor then holds D1 at ground.
uint16_t readPackMillivolts();

// Print one line with the pack voltage and the D1 voltage it was computed
// from. Cheap enough to call every cycle.
void packReport(uint32_t cycle);

#endif  // PACK_H
