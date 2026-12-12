#include "pack.h"

// D1 is AIN1. It is left exactly as reset configures it, with no pinMode(),
// because reset leaves the pin's digital input buffer disconnected, which is
// what an analog input wants. pinMode(INPUT) would connect it, and a digital
// input held between its logic thresholds (where this tap spends much of the
// pack's life) can pass current through both halves of its CMOS stage. The
// SAADC reads the pin through its own analog path either way.
static const uint8_t PACK_SENSE_PIN = A1;

// Same scale as telemetry.cpp: the 0.6 V internal reference at gain 1/6 gives
// a 3.6 V full scale, over 4096 counts at 12 bits.
static const uint32_t ADC_FULL_SCALE_MV = 3600;
static const uint32_t ADC_COUNTS        = 4096;

// Pack voltage divided by D1 voltage. Two equal 4.7 MOhm resistors make it 2 on
// paper. On a real board it also carries the resistors' tolerance (two 5 %
// parts land anywhere from about 1.90 to 2.11) and the SAADC's own gain error.
// Both are fixed per board, so one comparison corrects them together: measure
// the pack with a multimeter, then set this to that reading divided by the D1
// figure packReport() prints.
static const float PACK_DIVIDER_RATIO = 2.0f;

// A three-cell pack reads well above a volt even when exhausted, so anything
// lower means nothing is connected to the divider. That is the usual state on
// the bench, powered over USB, and the line says so instead of printing a bare
// 0 mV to puzzle over.
static const uint16_t NO_PACK_MV = 1000;

// The divider is also a low-pass filter. Its 100 nF sees the two resistors in
// parallel, 2.35 MOhm, which is a time constant of about a quarter of a second.
// So the reading follows the pack slowly: a dip lasting milliseconds, such as a
// radio transmission, barely moves it, and a freshly connected pack takes about
// a second to read correctly.

static uint16_t readSenseMillivolts() {
    const uint32_t counts = analogRead(PACK_SENSE_PIN);
    return (uint16_t)((counts * ADC_FULL_SCALE_MV) / ADC_COUNTS);
}

static uint16_t packFromSense(uint16_t sense_mv) {
    return (uint16_t)(sense_mv * PACK_DIVIDER_RATIO + 0.5f);
}

uint16_t readPackMillivolts() {
    return packFromSense(readSenseMillivolts());
}

// The tail of the line; each caller prints its own prefix first.
static void printReading() {
    const uint16_t sense_mv = readSenseMillivolts();
    const uint16_t pack_mv  = packFromSense(sense_mv);
    Serial.printf("pack %u mV (D1 %u mV)%s\n", pack_mv, sense_mv,
                  pack_mv < NO_PACK_MV ? " -- nothing on the divider?" : "");
}

void packBegin() {
    Serial.print("Boot telemetry: ");
    printReading();
}

void packReport(uint32_t cycle) {
    Serial.printf("cycle %lu: ", (unsigned long)cycle);
    printReading();
}

// Cost: one reading is the same 16x SAADC burst as a VDD reading, so it
// averages to nanoamps once per cycle (see the note at the end of
// telemetry.cpp). The divider's own ~0.5 uA standing draw is the real cost, and
// it is a hardware one: _spec/transmitter-wiring.md explains why that is
// accepted.
