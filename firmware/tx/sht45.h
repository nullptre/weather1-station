#ifndef SHT45_H
#define SHT45_H

#include <stdint.h>

// Adafruit SHT45 temperature/humidity module (PID 5665), wired per
// _spec/transmitter-wiring.md: I2C on D4/D5, address 0x44.
//
// The module's VIN comes through the P-channel rail switch on D3
// (_spec/transmitter-wiring.md). Each call below powers it, waits for the rail
// to settle, and switches it off again before returning, with the bus lines
// parked low — see sht45.cpp for the ordering that keeps those lines from
// powering it instead.
//
// No Arduino types here: the transmitter's cycle includes this header, and the
// host tests link a fake behind it (_spec/hardware-architecture.md §21).

// How a bus session ended. Named rather than a bool because a retry has to
// tell "still busy" apart from "answered with corrupt data", and a failed
// reading should say in the log which it was.
enum Sht45Result {
    SHT45_RESULT_OK,
    SHT45_RESULT_BUS_LOW,    // a bus line stayed low with the rail on
    SHT45_RESULT_CMD_NACK,   // the command byte itself was not acknowledged
    SHT45_RESULT_NO_ANSWER,  // the read was NACKed: absent, unpowered, or busy
    SHT45_RESULT_BAD_CRC,    // six bytes came back and failed their checksums
};

// Power the module, bring the bus up, identify the sensor by its serial
// number, and switch both off again. Prints what it found.
//
// Safe to call with no module wired: it reports the absence. Returns true if
// an SHT45 answered.
bool sht45Begin();

// True if sht45Begin() found a sensor.
bool sht45Present();

// Take one high-repeatability reading and return the sensor's two raw words;
// convert.h turns them into units. Prints nothing. *attempts is how many reads
// it took the sensor to answer — more than one means the conversion wait has
// become marginal. Call only when sht45Present().
Sht45Result sht45Measure(uint16_t *t_word, uint16_t *rh_word, uint8_t *attempts);

// One line describing a result, for a log.
const char *sht45ResultText(Sht45Result result);

#endif  // SHT45_H
