#ifndef RECEIVER_H
#define RECEIVER_H

#include <stdint.h>

#include "clock.h"
#include "packet.h"
#include "tracker.h"
#include "units.h"

// One receiver step: sleep to the next listen or refresh, run it to its end,
// and say what happened. The requirements are the `rx-cycle` and `rx-display`
// capabilities in OpenSpec; why a listen ends where it does:
// _spec/arrival-tracking.md, "When a Listen Ends"; why a refresh waits for a
// gap: _spec/receiver-display.md, "When the Panel Refreshes".
//
// It calls the radio, the panel and the clock only through their headers, so
// the host tests run it unchanged against fakes
// (_spec/hardware-architecture.md §21).

// How often the panel refreshes, in seconds, whatever the cycle interval
// (_spec/receiver-display.md, "When the Panel Refreshes").
static const uint32_t RECEIVER_REFRESH_PERIOD_S = 300;

// A refresh starts only when no listen begins within this long
// (_spec/receiver-display.md, "When the Panel Refreshes").
static const Ticks RECEIVER_REFRESH_GAP = 5 * TICKS_PER_SECOND;

// While a listen searches, the red LED is lit for the first RECEIVER_FLASH_LIT
// ticks of every RECEIVER_FLASH_PERIOD, counted from the listen's start: 51
// ticks, 49.8 ms, every 2 s (_spec/receiver-display.md, "Showing a Search").
static const Ticks RECEIVER_FLASH_PERIOD = 2 * TICKS_PER_SECOND;
static const Ticks RECEIVER_FLASH_LIT    = 50 * TICKS_PER_SECOND / 1000;

// The most packets one listen keeps for its report. A listen is shorter than
// two of any unit's intervals, so it hears each unit at most twice.
static const uint8_t RECEIVER_MAX_ARRIVALS = 2 * UNIT_COUNT;

// One accepted packet.
struct ReceiverArrival {
    Arrival arrival;   // what it did to its unit: residual, reboot
    Packet  packet;
    int16_t rssi_dbm;
    Ticks   tick;      // its sync word's tick, the arrival time
};

// What one step did, for main.cpp to print once it is over: nothing is
// printed inside a listen.
struct ReceiverReport {
    bool    refreshed;  // a refresh, not a listen
    uint8_t passed;     // tracked units whose window passed unopened: a miss each

    // A listen.
    Listen          listen;
    Ticks           ended;          // when it ended
    bool            radio_failed;   // no radio, or it never woke: the listen was slept through
    uint8_t         heard;          // units heard in it
    uint8_t         missed;         // tracked units whose window ended without them
    uint8_t         arrival_count;
    ReceiverArrival arrivals[RECEIVER_MAX_ARRIVALS];
    uint8_t         crc_failed;     // packets that failed the CRC
    uint8_t         undecodable;    // passed the CRC, but no packet version the codec knows
    uint8_t         not_built;      // decoded, but named a unit with no built row
    bool            noise_valid;
    int16_t         noise_dbm;      // the last noise floor it measured

    // A refresh.
    Ticks refresh_start;
    Ticks refresh_end;
    bool  refresh_ok;
};

// Start from now: every built unit searched at once, the first refresh one
// refresh period away, the counters and the uptime at zero. Call once, at boot,
// after the watchdog is started.
void receiverBegin(uint32_t refresh_period_s);

// Run one step: the next listen or the next refresh, whichever comes first,
// with the watchdog fed on waking and after it.
ReceiverReport receiverStep();

// Time since receiverBegin(), across the tick wrap.
uint64_t receiverUptimeTicks();

#endif  // RECEIVER_H
