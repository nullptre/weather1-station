#ifndef CONVERT_H
#define CONVERT_H

#include <stdint.h>

// What the transmitter's raw readings mean in the units the packet carries
// (firmware/shared/packet.h). Pure: no Arduino and no registers, so the host
// tests check every conversion directly.

// SHT45 words to hundredths, rounded to the nearest (Sensirion SHT4x datasheet
// section 4.6; both scales are over 2^16 - 1, not 2^16).
int16_t convertSht45Temperature(uint16_t word);  // 0.01 °C: 0 -> -4500, 65535 -> 13000
int16_t convertSht45Humidity(uint16_t word);     // 0.01 %RH: 0 -> -600, 65535 -> 11900

// SAADC counts at D1 — 12 bits over the 3.6 V full scale telemetryBegin() sets
// up — to the voltage at the pin, and to the pack voltage the divider scales
// down to it. Both in millivolts.
uint16_t convertAdcMillivolts(uint16_t counts);
uint16_t convertPackMillivolts(uint16_t counts);

// The POWER.RESETREAS bits the reset reason is read from. Defined here rather
// than taken from the nRF headers so the host tests can use them; main.cpp
// checks them against those headers at compile time.
static const uint32_t CONVERT_RESETREAS_RESETPIN = 1ul << 0;
static const uint32_t CONVERT_RESETREAS_DOG      = 1ul << 1;
static const uint32_t CONVERT_RESETREAS_SREQ     = 1ul << 2;
static const uint32_t CONVERT_RESETREAS_LOCKUP   = 1ul << 3;

// The reset reason the packet carries (PACKET_RESET_* in packet.h), from the
// RESETREAS value the core latched before setup(). No bit set is a power-on
// or a brownout. Where several bits are set, the first of reset pin, watchdog,
// software request and CPU lockup wins — the same order resetReasonText()
// in telemetry.cpp reports them in. Any other bit alone is "other".
uint8_t convertResetReason(uint32_t resetreas);

#endif  // CONVERT_H
