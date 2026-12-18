#ifndef CC1101_H
#define CC1101_H

#include <stddef.h>
#include <stdint.h>

#include "clock.h"

// CC1101 433 MHz transceiver. Transmitters and receivers give the radio the
// same pads — SPI on D8/D9/D10, CSN on D7, GDO0 on D6, GDO2 on D2 — so one
// driver serves both (_spec/transmitter-wiring.md, _spec/receiver-wiring.md).
//
// Both halves of the link are here, though the finished system uses one each:
// transmitters only ever send and the receiver only ever listens
// (_spec/arrival-tracking.md). Every call leaves the chip in its ~0.2 uA SLEEP
// state, on the failure paths as well as the successful ones, so the board's
// idle current can be measured with the radio attached.
//
// No Arduino types here: the transmitter's cycle includes this header, and the
// host tests link a fake behind it (_spec/hardware-architecture.md §21).

// Output power, the value written to PATABLE[0]. TI's recommended settings for
// the 433 MHz band, with the TX current each one costs (datasheet Table 4):
//
//   0x12 = -30 dBm (11.9 mA)   0x34 = -10 dBm (14.5 mA)   0xC8 = +5  dBm (25.8 mA)
//   0x0E = -20 dBm (12.6 mA)   0x60 =  -5 dBm (16.6 mA)   0xC0 = +10 dBm (29.2 mA)
//   0x1D = -15 dBm (13.1 mA)   0x84 =   0 dBm (16.9 mA)
//
// 0 dBm is the default: it exercises the PA and the supply without needing a
// well-matched antenna to be safe, and it stays far inside any 433 MHz ISM
// power limit. An outdoor unit will want 0xC0; the indoor one deliberately less
// (devices.md section 2).
static const uint8_t CC1101_PATABLE_0DBM  = 0x84;
static const uint8_t CC1101_PATABLE_10DBM = 0xC0;

// Reset the chip, load the 433 MHz configuration and the given output power,
// verify the SPI link works in both directions, and leave the radio in SLEEP.
// Prints what it found.
//
// Safe to call with no module wired: it reports the absence and every later
// call becomes a no-op rather than a hang. Returns true if a CC1101 answered.
bool cc1101Begin(uint8_t patable0 = CC1101_PATABLE_0DBM);

// True if cc1101Begin() found a chip.
bool cc1101Present();

// How a transmission ended. Every outcome leaves the chip in SLEEP, except
// CC1101_SEND_NOT_ASLEEP, which is the one that says it may not be.
enum Cc1101SendResult {
    CC1101_SEND_OK,
    CC1101_SEND_NO_RADIO,    // cc1101Begin() found no chip; nothing was attempted
    CC1101_SEND_BAD_LENGTH,  // payload empty, or longer than the radio's PKTLEN
    CC1101_SEND_NO_WAKE,     // SO stayed high: the chip never left SLEEP
    CC1101_SEND_NO_SYNC,     // GDO0 never rose: the transmission never started
    CC1101_SEND_NO_END,      // GDO0 never fell: the transmission never finished
    CC1101_SEND_NOT_IDLE,    // the packet ended, but the chip was not in IDLE after it
    CC1101_SEND_NOT_ASLEEP,  // IDLE never reached afterwards, so SPWD may be ignored;
                             // outranks every other outcome
};

// Wake the radio, transmit one packet carrying payload, and put the chip
// straight back to SLEEP. The radio adds the length byte and the CRC-16.
// Prints nothing, so it can run inside the transmitter's cycle.
Cc1101SendResult cc1101Send(const uint8_t *payload, uint8_t len);

// One line describing a result, for a log.
const char *cc1101SendResultText(Cc1101SendResult result);

// What one receive window heard. Filled in by cc1101ReceiveWindow() whether or
// not a packet arrived: on a quiet channel the noise floor is the only reading,
// and it is the useful one.
struct Cc1101Rx {
    bool     sync;        // GDO0 rose: a sync word arrived
    Ticks    sync_tick;   // when it did, the packet's arrival time; valid with sync
    bool     ended;       // GDO0 fell again: the packet finished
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
    bool     asleep;      // the radio reached IDLE and was sent to SLEEP after it
};

// Wake the radio, listen on 433.92 MHz until the tick `until` or the first sync
// word of any packet, read out whatever arrived, and put the chip straight back
// to SLEEP. A packet whose sync word arrives before `until` is read to its end
// even if that runs past it. Prints nothing, so it can run inside a listen.
// Fills *out in every case, including the failures.
//
// Returns false if the radio is absent or never woke — the window did not
// happen, and nothing in *out means anything. A window that opened and heard
// nothing returns true: silence is a result.
//
// Polls GDO0 for the whole window, which costs full CPU current (~5 mA) for its
// duration: _spec/arrival-tracking.md, "The First Tracker".
//
// With `waiting`, calls it on every pass of the wait for the sync word, with
// the tick that pass read, and never in the wait for the packet's end: work
// the caller needs done while the radio keeps listening.
bool cc1101ReceiveWindow(Ticks until, Cc1101Rx *out, void (*waiting)(Ticks now) = nullptr);

// One line describing a window that cc1101ReceiveWindow() returned true for,
// for a log.
void cc1101PrintRx(uint32_t cycle, const Cc1101Rx &rx);

#endif  // CC1101_H
