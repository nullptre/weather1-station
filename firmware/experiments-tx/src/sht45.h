#ifndef SHT45_H
#define SHT45_H

#include <Arduino.h>

// Adafruit SHT45 temperature/humidity module (PID 5665), wired per
// _spec/transmitter-wiring.md: I2C on D4/D5, address 0x44.
//
// Enough to prove the sensor is alive, take one reading per cycle and leave
// the module unpowered and the I2C peripheral switched off in between, so the
// board's idle current can be measured with the module attached.
//
// The module's VIN comes through the P-channel rail switch on D3
// (_spec/transmitter-wiring.md). Each call below powers it, waits for the rail
// to settle, and switches it off again before returning — see sht45.cpp for
// the ordering that keeps the bus lines from powering it instead.

// Power the module, bring the bus up, identify the sensor by its serial
// number, and switch both off again. Prints what it found.
//
// Safe to call with no module wired: it reports the absence and every later
// call becomes a no-op rather than a hang. Returns true if an SHT45 answered.
bool sht45Begin();

// True if sht45Begin() found a sensor.
bool sht45Present();

// Take one high-repeatability temperature and humidity reading and print it.
// Returns false if the sensor is absent, did not answer, or returned data that
// failed its checksum — in which case nothing is printed as a reading, and the
// module is still left unpowered.
bool sht45Read(uint32_t cycle);

#endif  // SHT45_H
