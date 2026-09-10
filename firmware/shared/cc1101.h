#ifndef CC1101_H
#define CC1101_H

#include <Arduino.h>

// CC1101 433 MHz transceiver. Transmitters and receivers give the radio the
// same pads — SPI on D8/D9/D10, CSN on D7, GDO0 on D6, GDO2 on D2 — so one
// driver serves both (_spec/transmitter-wiring.md, _spec/receiver-wiring.md).
//
// Both halves of the link are here, though the finished system uses one each:
// transmitters only ever send and the receiver only ever listens
// (_spec/arrival-tracking.md). Both paths stay in the driver because the
// experiments exercise them from either board. Every call leaves the chip in its
// ~0.2 uA SLEEP state, on the failure paths as well as the successful ones, so
// the board's idle current can be measured with the radio attached.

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

// What one receive window heard. Filled in by cc1101ReceiveWindow() whether or
// not a packet arrived: on a quiet channel the noise floor is the only reading,
// and it is the useful one.
struct Cc1101Rx {
    bool     packet;      // a packet arrived and was read out of the FIFO
    bool     crc_ok;      // its CRC passed — the chip checks it, we only report
    uint8_t  length;      // payload bytes, excluding the length byte
    uint8_t  payload[64];
    int16_t  rssi_dbm;    // signal strength of that packet
    uint8_t  lqi;         // link quality: lower is better, 0 is perfect
    int16_t  noise_dbm;   // channel RSSI at the end of the window
    bool     noise_valid;
    uint32_t listened_ms; // how long the receiver was actually armed
    uint8_t  marcstate;   // radio state when the window closed
    bool     overflow;    // the RX FIFO overflowed during the window
};

// Wake the radio, listen on 433.92 MHz for window_ms, read out whatever
// arrived, and put the chip straight back to SLEEP. Prints one line of
// diagnostics. Fills *out in every case, including the failures.
//
// Returns false if the radio is absent or never woke — the window did not
// happen, and nothing in *out means anything. A window that opened and heard
// nothing returns true: silence is a result.
//
// Polls GDO0 for the whole window, which costs full CPU current (~5 mA) for its
// duration. That is the same compromise the transmit path makes, and the same
// one a finished receiver should not: hardware-architecture.md section 19 has
// the MCU sleeping on this pin's interrupt instead.
bool cc1101ReceiveWindow(uint32_t cycle, uint32_t window_ms, Cc1101Rx *out);

#endif  // CC1101_H
