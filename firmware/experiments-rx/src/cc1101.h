#ifndef CC1101_H
#define CC1101_H

#include <Arduino.h>

// CC1101 433 MHz transceiver, wired per _spec/receiver-wiring.md:
// SPI on D8/D9/D10, CSN on D7, GDO0 on D6, GDO2 on D2.
//
// This is the transmit half only — enough to prove the radio is alive, put a
// packet on the air and get the chip back down to its ~0.2 uA SLEEP state so
// the board's idle current can be measured with the radio attached. A receiver
// needs it too (_spec/scheduling-protocol.md), and the receive half is what
// gets added here.

// Reset the chip, load the 433 MHz configuration, verify the SPI link works in
// both directions, and leave the radio in SLEEP. Prints what it found.
//
// Safe to call with no module wired: it reports the absence and every later
// call becomes a no-op rather than a hang. Returns true if a CC1101 answered.
bool cc1101Begin();

// True if cc1101Begin() found a chip.
bool cc1101Present();

// Wake the radio, transmit one packet of random bytes, and put it straight
// back to SLEEP. Prints the payload and the measured air time. Returns false
// if the radio is absent, never woke, or the transmission did not complete —
// in which case the chip is still left in SLEEP.
bool cc1101SendRandomPacket(uint32_t cycle);

#endif  // CC1101_H
