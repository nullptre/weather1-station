#ifndef CYCLE_H
#define CYCLE_H

#include <stdint.h>

#include "cc1101.h"
#include "packet.h"
#include "schedule.h"
#include "sht45.h"

// One transmitter cycle: wait for the deadline, measure, build the packet, wait
// for the transmit instant, send, feed the watchdog. The requirements are the
// `tx-cycle` capability in OpenSpec; why it runs in this order:
// _spec/hardware-architecture.md §19, "The Cycle in Firmware".
//
// It calls the drivers only through their headers, so the host tests run it
// unchanged against fakes (_spec/hardware-architecture.md §21).

// What one cycle did, for main.cpp to print once the packet is out.
struct CycleReport {
    Packet           packet;           // as sent; its mask says which values it carries
    Ticks            deadline;         // D(n)
    Ticks            measure_ticks;    // from the deadline until the packet was ready
    bool             overrun;          // the packet was ready after the transmit instant
    Ticks            sent_at;          // when the send started, or would have
    bool             sensor_measured;  // an SHT45 was found at boot and asked
    Sht45Result      sensor;           // its result, when sensor_measured
    uint8_t          sensor_attempts;
    uint16_t         pack_mv;          // as read, whether or not the packet carries it
    Cc1101SendResult radio;
};

// Fix the reset reason every packet until the next boot carries, and start the
// sequence at 0. Call once, at boot.
void cycleBegin(uint8_t reset_reason);

// Run one cycle. Prints nothing: the caller logs the report afterwards, so
// nothing USB does can move the transmit instant.
CycleReport cycleRun();

#endif  // CYCLE_H
