#include "convert.h"

#include "packet.h"

// --- SHT45 --------------------------------------------------------------------
//
// In unsigned 32-bit integers: 17500 * 65535 is about 1.15e9, well inside the
// range, and adding 32767 before dividing by 65535 rounds to the nearest
// hundredth — the remainder can never be exactly half of 65535, so there is no
// tie to break. The offsets are whole hundredths, so rounding the scaled part
// alone rounds the result, and both endpoints come out exact.

int16_t convertSht45Temperature(uint16_t word) {
    const uint32_t scaled = (17500u * (uint32_t)word + 32767u) / 65535u;
    return (int16_t)(-4500 + (int32_t)scaled);
}

// Not clamped to 0-100 %RH, although the datasheet suggests it:
// _spec/hardware-architecture.md §20, "Why the Packet Has This Shape".
int16_t convertSht45Humidity(uint16_t word) {
    const uint32_t scaled = (12500u * (uint32_t)word + 32767u) / 65535u;
    return (int16_t)(-600 + (int32_t)scaled);
}

// --- Pack voltage -------------------------------------------------------------

// Same scale as telemetry.cpp: the 0.6 V internal reference at gain 1/6 gives
// a 3.6 V full scale, over 4096 counts at 12 bits.
static const uint32_t ADC_FULL_SCALE_MV = 3600;
static const uint32_t ADC_COUNTS        = 4096;

// Pack voltage divided by D1 voltage. Two equal 4.7 MOhm resistors make it 2 on
// paper. On a real board it also carries the resistors' tolerance (two 5 %
// parts land anywhere from about 1.90 to 2.11) and the SAADC's own gain error.
// Both are fixed per board, so one comparison corrects them together: measure
// the pack with a multimeter, then set this to that reading divided by the D1
// millivolts the boot log prints.
static const float PACK_DIVIDER_RATIO = 2.0f;

uint16_t convertAdcMillivolts(uint16_t counts) {
    return (uint16_t)(((uint32_t)counts * ADC_FULL_SCALE_MV) / ADC_COUNTS);
}

uint16_t convertPackMillivolts(uint16_t counts) {
    return (uint16_t)(convertAdcMillivolts(counts) * PACK_DIVIDER_RATIO + 0.5f);
}

// --- Reset reason -------------------------------------------------------------

uint8_t convertResetReason(uint32_t resetreas) {
    if (resetreas == 0)                         return PACKET_RESET_POWER_ON;
    if (resetreas & CONVERT_RESETREAS_RESETPIN) return PACKET_RESET_PIN;
    if (resetreas & CONVERT_RESETREAS_DOG)      return PACKET_RESET_WATCHDOG;
    if (resetreas & CONVERT_RESETREAS_SREQ)     return PACKET_RESET_SOFTWARE;
    if (resetreas & CONVERT_RESETREAS_LOCKUP)   return PACKET_RESET_LOCKUP;
    return PACKET_RESET_OTHER;
}
