#ifndef INTERVAL_H
#define INTERVAL_H

#include <stdint.h>

// The cycle interval, in seconds: how often a transmitter sends. Shared,
// because the receiver has to expect what the transmitters send. 300 s in
// service (_spec/hardware-architecture.md §19, "Transmission Intervals");
// 30 s while the boards are tested on the bench.
static const uint32_t CYCLE_INTERVAL_S = 30;

#endif  // INTERVAL_H
