#include <Arduino.h>
#include <Wire.h>

#include "sht45.h"

// --- Wiring on this unit ------------------------------------------------------
//
// From _spec/transmitter-wiring.md: SDA on D4, SCL on D5, address 0x44, which
// is fixed in the part and cannot be changed. No external pull-ups — the
// Adafruit board carries 10 kOhm on both sides of its level shifter.
//
// One deliberate departure from that document: **the module's VIN is on the
// permanent 3V3 rail, not behind the D3 rail switch.** The switch is what the
// built transmitters will get, because the breakout's LDO and hard-wired power
// LED draw on the order of 190 uA against a ~5 uA device budget
// (_spec/lessons-learned/breakout-boards-are-not-their-chips.md). Leaving it
// out here is the point of the experiment rather than an omission: with the
// module permanently powered, the idle current this firmware measures is the
// module's own standing draw, which that file estimates from a schematic and
// has never put a meter on. D3 is therefore untouched by this code.
static const uint8_t SHT45_ADDR = 0x44;

// Commands, from the Sensirion SHT4x datasheet section 4.5. Each is a single
// byte with no register address in front of it: the SHT4x has no register map,
// only commands.
static const uint8_t SHT45_CMD_MEASURE_HIGH = 0xFD;  // T + RH, high repeatability
static const uint8_t SHT45_CMD_READ_SERIAL  = 0x89;
static const uint8_t SHT45_CMD_SOFT_RESET   = 0x94;

// The sensor does not stretch the clock while it converts — it simply does not
// answer, and a read attempted too early is NACKed. So the wait is the master's
// job. High repeatability is 6.9 ms typical, 8.2 ms maximum (datasheet Table 4)
// and a soft reset needs 1 ms.
//
// Both figures are asked for with margin, because delay() on this core delivers
// less time than its argument says: the ms-to-tick conversion truncates, the USB
// CDC flush is *subtracted* from the wait, and vTaskDelay may return a tick
// early — delay(10) guarantees about 8.8 ms, which is barely over the sensor's
// worst case. _spec/lessons-learned/time-is-counted-in-ticks.md has the
// arithmetic. The retry below is what actually makes the timing safe; this is
// only the value that makes one attempt normally enough.
static const uint32_t SHT45_MEASURE_MS  = 12;
static const uint32_t SHT45_RESET_MS    = 3;
static const uint32_t SHT45_RETRY_MS    = 2;
static const uint8_t  SHT45_MAX_ATTEMPTS = 4;

static bool     sht45_ok     = false;  // did a sensor answer during sht45Begin()?
static uint32_t sht45_serial = 0;

// How a transfer ended. Named rather than a bool because the retry below has to
// tell "still busy" apart from "answered with corrupt data" — the first is worth
// waiting out, the second never is — and because a failed reading should say in
// the log which of the two it was.
enum Sht45Result {
    SHT45_RESULT_OK,
    SHT45_RESULT_CMD_NACK,   // the command byte itself was not acknowledged
    SHT45_RESULT_NO_ANSWER,  // the read was NACKed: absent, unpowered, or busy
    SHT45_RESULT_BAD_CRC,    // six bytes came back and failed their checksums
};

static const char *sht45ResultName(Sht45Result result) {
    switch (result) {
        case SHT45_RESULT_OK:       return "ok";
        case SHT45_RESULT_CMD_NACK: return "command not acknowledged";
        case SHT45_RESULT_NO_ANSWER: return "no answer";
        default:                    return "checksum failed";
    }
}

// --- The bus ------------------------------------------------------------------
//
// The core's `Wire` is TWIM0 (libraries/Wire/Wire_nRF52.cpp:406). Nothing
// collides with it: the radio is on SPIM3, and the Sense board's IMU sits on
// the separate TWIM1 behind `Wire1`.
//
// The flash-pointer trap that shapes cc1101.cpp does not reach here even though
// TWIM is an EasyDMA peripheral too. `Wire` copies everything through its own
// RingBuffer members (Wire_nRF52.cpp:225,162), which are in RAM by
// construction, so a command byte written from a `static const` is safe.

// The core's TwoWire spins on TWIM events with no timeout at all
// (Wire_nRF52.cpp:230,241,166), so a bus line held low never returns an error —
// it hangs the firmware. A *missing* module is not that case and is safe:
// Wire.begin() enables the nRF52840's internal pull-ups on both pads
// (Wire_nRF52.cpp:56,62), so an empty bus reads high, the address is NACKed and
// endTransmission() returns 2. A shorted wire or a confused device holding SDA
// down is the case worth checking for, and it costs ten microseconds to rule
// out before handing the pads to the peripheral.
static bool sht45BusIdle() {
    pinMode(SDA, INPUT_PULLUP);
    pinMode(SCL, INPUT_PULLUP);
    delayMicroseconds(10);  // let the pull-ups pull an undriven line up

    const bool sda = digitalRead(SDA) == HIGH;
    const bool scl = digitalRead(SCL) == HIGH;
    if (!sda || !scl) {
        Serial.printf("SHT45: I2C bus not idle (SDA %s, SCL %s), skipping\n",
                      sda ? "high" : "LOW", scl ? "high" : "LOW");
        return false;
    }
    return true;
}

// The bus is brought up per use and torn down again, the same shape the radio's
// SPI uses and for the same reason: a peripheral left enabled is a peripheral
// that may still be drawing current while the board is meant to be idle.
static bool sht45BusBegin() {
    if (!sht45BusIdle()) {
        return false;
    }
    Wire.begin();
    return true;
}

// Wire.end() clears TWIM0's ENABLE bit and stops there (Wire_nRF52.cpp:141): it
// does not clear PSEL and does not touch the pad configuration, so D4 and D5
// keep the internal pull-ups begin() gave them. That is the state to want here.
// Both lines idle high against the module's own pull-ups, so neither pull-up
// passes current, and the pads are never left floating.
//
// _spec/transmitter-wiring.md's rule to park D4/D5 *low* belongs to the switched
// rail and must not be carried over to this unit: driving both lines low into a
// module that is still powered sinks roughly 330 uA per line through its 10 kOhm
// pull-ups — several times the standing draw this experiment is trying to
// measure, in the name of saving power.
static void sht45BusEnd() {
    Wire.end();
}

// One command byte to the sensor. Returns false on a NACK, which is what a
// missing or unpowered module produces.
static bool sht45Command(uint8_t cmd) {
    Wire.beginTransmission(SHT45_ADDR);
    Wire.write(cmd);
    return Wire.endTransmission() == 0;
}

// CRC-8 over each 16-bit word the sensor returns: polynomial 0x31
// (x^8 + x^5 + x^4 + 1), initialised to 0xFF, no final XOR (datasheet section
// 4.4).
//
// Checking it is not optional. A half-connected or browning-out module answers
// with 0xFF bytes, and 0xFFFF converts to a perfectly plausible-looking 130 C
// at 119 %RH. The checksum is the only thing that separates that from a real
// reading, and it is why a failed read here prints an error instead of a number.
static uint8_t sht45Crc(const uint8_t *data, size_t len) {
    uint8_t crc = 0xFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8; bit++) {
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
        }
    }
    return crc;
}

// Read six bytes — two 16-bit words, each followed by its checksum — and return
// the two words with both checksums verified. Silent: it records why it failed
// and leaves the reporting to the caller, which is what lets a retry stay quiet.
static Sht45Result sht45ReadWords(uint16_t *first, uint16_t *second) {
    uint8_t buf[6];
    if (Wire.requestFrom(SHT45_ADDR, sizeof(buf)) != sizeof(buf)) {
        return SHT45_RESULT_NO_ANSWER;
    }
    for (size_t i = 0; i < sizeof(buf); i++) {
        buf[i] = (uint8_t)Wire.read();
    }

    if (sht45Crc(&buf[0], 2) != buf[2] || sht45Crc(&buf[3], 2) != buf[5]) {
        return SHT45_RESULT_BAD_CRC;
    }

    *first  = (uint16_t)((buf[0] << 8) | buf[1]);
    *second = (uint16_t)((buf[3] << 8) | buf[4]);
    return SHT45_RESULT_OK;
}

// Send a command, wait for the sensor, and read its two words back — retrying
// until it answers.
//
// The retry is the point. The sensor NACKs its address for as long as it is
// busy, so a read that comes back is proof the conversion finished, and that
// makes the read itself the completion test. The wait then only has to be long
// enough to make one attempt the normal case, which matters because delay() on
// this core is not a promise: it truncates the millisecond-to-tick conversion,
// deducts the USB CDC flush from the time requested, and may return a tick early
// (_spec/lessons-learned/time-is-counted-in-ticks.md). Trusting a single timed
// wait would make the reading depend on whether a serial monitor happened to be
// attached.
//
// `attempts` reports how many it took, so a wait that has quietly become
// marginal shows up in the log as a number greater than one rather than as
// nothing at all.
static Sht45Result sht45Exchange(uint8_t cmd, uint32_t wait_ms,
                                 uint16_t *first, uint16_t *second,
                                 uint8_t *attempts) {
    *attempts = 0;

    if (!sht45Command(cmd)) {
        return SHT45_RESULT_CMD_NACK;
    }

    delay(wait_ms);

    Sht45Result result = SHT45_RESULT_NO_ANSWER;
    for (uint8_t i = 1; i <= SHT45_MAX_ATTEMPTS; i++) {
        *attempts = i;
        result = sht45ReadWords(first, second);

        // Only a NACK is worth waiting out — it is the sensor saying "still
        // busy". Six bytes that fail their checksums are corruption, and
        // retrying would only paper over it.
        if (result != SHT45_RESULT_NO_ANSWER) {
            return result;
        }
        delay(SHT45_RETRY_MS);
    }
    return result;
}

bool sht45Begin() {
    sht45_ok = false;

    if (!sht45BusBegin()) {
        Serial.println("SHT45: bus unusable, sensor steps will be skipped");
        return false;
    }

    // Soft reset first, so a sensor left mid-command or with its heater on by a
    // previous run starts from a known state. A reset is not a presence check:
    // it is a write, and a NACKed write says only that nobody answered.
    if (sht45Command(SHT45_CMD_SOFT_RESET)) {
        delay(SHT45_RESET_MS);
    }

    // Identify the part by its serial number rather than by whether the address
    // was acknowledged. This is the same reasoning as reading the CC1101's
    // VERSION register (_spec/lessons-learned/cc1101-over-nrf52840-spi.md §5):
    // an ACK proves something is on the bus at 0x44, while a serial number that
    // survives its checksum proves the sensor answered and the data path works
    // in both directions.
    uint16_t hi = 0, lo = 0;
    uint8_t  attempts = 0;
    const Sht45Result result =
        sht45Exchange(SHT45_CMD_READ_SERIAL, SHT45_MEASURE_MS, &hi, &lo, &attempts);
    sht45BusEnd();

    if (result != SHT45_RESULT_OK) {
        Serial.printf("SHT45: %s at 0x%02X, sensor steps will be skipped\n",
                      sht45ResultName(result), SHT45_ADDR);
        return false;
    }

    sht45_serial = ((uint32_t)hi << 16) | lo;
    sht45_ok     = true;

    Serial.printf("SHT45: serial 0x%08lX at 0x%02X, VIN on the permanent 3V3 rail "
                  "(no D3 rail switch on this unit)\n",
                  (unsigned long)sht45_serial, SHT45_ADDR);
    return true;
}

bool sht45Present() {
    return sht45_ok;
}

bool sht45Read(uint32_t cycle) {
    if (!sht45_ok) {
        Serial.printf("cycle %lu: SHT45 absent, no reading\n", (unsigned long)cycle);
        return false;
    }

    if (!sht45BusBegin()) {
        return false;
    }

    // The CPU stops for the conversion rather than spinning through it: the wait
    // inside sht45Exchange() is delay(), which is vTaskDelay() on this core —
    // see the note on the sleep in main.cpp.
    const uint32_t started = micros();

    uint16_t t_ticks = 0, rh_ticks = 0;
    uint8_t  attempts = 0;
    const Sht45Result result =
        sht45Exchange(SHT45_CMD_MEASURE_HIGH, SHT45_MEASURE_MS,
                      &t_ticks, &rh_ticks, &attempts);

    // Elapsed time is in units of 976.6 us whatever it prints, because micros()
    // is the FreeRTOS tick in disguise on this core
    // (_spec/lessons-learned/time-is-counted-in-ticks.md). It is here to show
    // roughly what a reading costs the awake window, not to time the bus.
    const uint32_t elapsed = micros() - started;

    // Switch the peripheral off before printing: the USB write is far slower
    // than the bus teardown, and nothing about the reading needs TWIM enabled.
    sht45BusEnd();

    if (result != SHT45_RESULT_OK) {
        Serial.printf("cycle %lu: SHT45 read failed after %u attempt%s: %s\n",
                      (unsigned long)cycle, attempts, attempts == 1 ? "" : "s",
                      sht45ResultName(result));
        return false;
    }

    // Datasheet section 4.6. Both scales are over 2^16 - 1, not 2^16.
    const float t_c = -45.0f + 175.0f * (float)t_ticks / 65535.0f;
    const float rh  = -6.0f + 125.0f * (float)rh_ticks / 65535.0f;

    // The humidity formula runs slightly past its endpoints by design — the
    // datasheet asks for the result to be limited to 0-100 %RH afterwards. The
    // raw ticks are printed alongside, so a reading that was clipped is still
    // recognisable as such in the log.
    const float rh_clamped = rh < 0.0f ? 0.0f : (rh > 100.0f ? 100.0f : rh);

    // Loud when it happens, invisible when it does not: needing a second attempt
    // means the nominal wait no longer covers the conversion, which is worth
    // seeing long before it becomes a failed reading.
    if (attempts > 1) {
        Serial.printf("cycle %lu: SHT45 answered on attempt %u\n",
                      (unsigned long)cycle, attempts);
    }

    Serial.printf("cycle %lu: SHT45 %.2f C, %.2f %%RH (raw %04X/%04X, %lu us)\n",
                  (unsigned long)cycle, t_c, rh_clamped, t_ticks, rh_ticks,
                  (unsigned long)elapsed);
    return true;
}

// What this costs, and what the idle measurement should therefore show.
//
// Awake: the whole read is one command byte, a ~10 ms wait and six bytes back.
// The wait dominates it, and the CPU sleeps through the wait, so the reading
// adds roughly 10 ms of low-power time and a few hundred microseconds of bus
// activity per cycle — not enough to matter against the awake window itself.
//
// Idle: this is the number the experiment is for. The MCU side should cost
// nothing measurable — TWIM0 is disabled between cycles and both pads sit high —
// so whatever the idle current rises by, against the 4.55 uA this board idles at
// without the module (_spec/lessons-learned/power-entry-into-the-xiao.md), is the
// Adafruit breakout's own standing draw. The estimate to check it against is
// ~130-190 uA, worked out from the published schematic and never measured:
// _spec/lessons-learned/breakout-boards-are-not-their-chips.md.
//
// Two outcomes are worth telling apart. A rise in the same ballpark as that
// estimate confirms the LDO-plus-power-LED explanation and, with it, the case
// for the D3 rail switch. A rise of a few hundred microamps *more* than the
// estimate would point at the MCU instead — TWIM left drawing current after
// ENABLE is cleared, which is the same shape of trap as QSPI anomaly 122 and
// SPIM3 anomaly 195 elsewhere in this firmware, and would be the thing to chase.
