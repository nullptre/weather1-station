#include <Arduino.h>

#include "convert.h"
#include "pack.h"

// D1 is AIN1. It is left exactly as reset configures it, with no pinMode(),
// because reset leaves the pin's digital input buffer disconnected, which is
// what an analog input wants. pinMode(INPUT) would connect it, and a digital
// input held between its logic thresholds (where this tap spends much of the
// pack's life) can pass current through both halves of its CMOS stage. The
// SAADC reads the pin through its own analog path either way.
static const uint8_t PACK_SENSE_PIN = A1;

// The divider is also a low-pass filter. Its 100 nF sees the two resistors in
// parallel, 2.35 MOhm, which is a time constant of about a quarter of a second.
// So the reading follows the pack slowly: a dip lasting milliseconds, such as a
// radio transmission, barely moves it, and a freshly connected pack takes about
// a second to read correctly.

static uint16_t readCounts() {
    return (uint16_t)analogRead(PACK_SENSE_PIN);
}

uint16_t packReadMillivolts() {
    return convertPackMillivolts(readCounts());
}

// The D1 figure is printed alongside because it is what the divider ratio in
// convert.cpp is calibrated from.
void packBegin() {
    const uint16_t counts  = readCounts();
    const uint16_t pack_mv = convertPackMillivolts(counts);
    Serial.printf("Boot telemetry: pack %u mV (D1 %u mV)%s\n", pack_mv,
                  convertAdcMillivolts(counts),
                  pack_mv < PACK_ABSENT_BELOW_MV
                      ? " -- nothing on the divider, left out of packets"
                      : "");
}

// Cost: one reading is the same 16x SAADC burst as a VDD reading, so it
// averages to nanoamps once per cycle (see the note at the end of
// telemetry.cpp). The divider's own ~0.5 uA standing draw is the real cost, and
// it is a hardware one: _spec/transmitter-wiring.md explains why that is
// accepted.
