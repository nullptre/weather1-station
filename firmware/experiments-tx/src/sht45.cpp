#include <Arduino.h>
#include <Wire.h>

#include "sht45.h"

// --- Wiring on this unit ------------------------------------------------------
//
// From _spec/transmitter-wiring.md: SDA on D4, SCL on D5, address 0x44, which
// is fixed in the part and cannot be changed. No external pull-ups — the
// Adafruit board carries 10 kOhm on both sides of its level shifter.
//
// The module's VIN comes through a P-channel high-side switch whose gate is on
// D3, with a 100 kOhm pull-up holding it off from reset until firmware asks.
// The breakout's LDO and hard-wired power LED draw ~180 uA whenever it is
// powered, against a ~5 uA device budget
// (_spec/lessons-learned/breakout-boards-are-not-their-chips.md), so the rail
// is on only for the length of one bus session and switched off at the end of
// every one, the failure paths included.
static const uint8_t SHT45_ADDR = 0x44;

static const uint8_t PIN_SENSOR_RAIL = D3;  // P0.29, P-FET gate, LOW = powered

// The module's LDO has to start and its ~20 uF of bulk capacitance has to
// charge, and then the SHT45 itself needs up to 1 ms after power-up before it
// answers. delay(10) guarantees about 8.8 ms on this core
// (_spec/lessons-learned/time-is-counted-in-ticks.md), several times what that
// adds up to — and the CPU sleeps through it rather than spinning.
static const uint32_t SHT45_RAIL_SETTLE_MS = 10;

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

// The lines are released before the rail comes up, so the module powers up
// into its own pull-ups. Left parked low, they would sink ~330 uA each through
// those 10 kOhm resistors for the whole settle.
static void sht45RailOn() {
    pinMode(SDA, INPUT);
    pinMode(SCL, INPUT);
    pinMode(PIN_SENSOR_RAIL, OUTPUT);
    digitalWrite(PIN_SENSOR_RAIL, LOW);
    delay(SHT45_RAIL_SETTLE_MS);
}

// The lines are parked low *before* the rail goes off, SCL first so the second
// edge is a data change rather than a START. An unpowered module whose bus pins
// are held high feeds itself through its protection diodes and its VIN-side
// pull-ups, and the switch then saves nothing (_spec/transmitter-wiring.md,
// Gotchas). OUTPUT also clears the internal pull-ups Wire.begin() put on both
// pads. While the module is still powered the low lines cost ~660 uA, for the
// microseconds until the next line cuts it off.
//
// D3 is driven high rather than released: the gate pull-up alone would hold
// the switch off, but driving it keeps the switch off without depending on it,
// and both ends of that 100 kOhm then sit at 3.3 V, so it passes no current.
static void sht45RailOff() {
    pinMode(SCL, OUTPUT);
    digitalWrite(SCL, LOW);
    pinMode(SDA, OUTPUT);
    digitalWrite(SDA, LOW);
    digitalWrite(PIN_SENSOR_RAIL, HIGH);
}

// The core's TwoWire spins on TWIM events with no timeout at all
// (Wire_nRF52.cpp:230,241,166), so a bus line held low never returns an error —
// it hangs the firmware. So both lines are read before the pads go to the
// peripheral, and they are read with the internal pull-ups *off*: with the rail
// up, the only thing that lifts them is the module's own VIN-side pull-ups, so
// two high lines are the evidence that D3 actually powered it. Internal
// pull-ups would hide a dead switch: through those same 10 kOhm resistors they
// back-power an unswitched module well enough for it to answer.
//
// A *missing* module leaves both lines floating, and either reading is safe.
// Low is reported here; high goes on to Wire.begin(), which enables the internal
// pull-ups (Wire_nRF52.cpp:56,62), so the address is NACKed and
// endTransmission() returns 2.
static bool sht45BusIdle() {
    const bool sda = digitalRead(SDA) == HIGH;
    const bool scl = digitalRead(SCL) == HIGH;
    if (!sda || !scl) {
        Serial.printf("SHT45: bus not pulled up with the rail on (SDA %s, SCL %s): "
                      "module unpowered or a line shorted, check D3 and the rail "
                      "switch; skipping\n",
                      sda ? "high" : "LOW", scl ? "high" : "LOW");
        return false;
    }
    return true;
}

// The bus is brought up per use and torn down again, the same shape the radio's
// SPI uses and for the same reason: a peripheral left enabled is a peripheral
// that may still be drawing current while the board is meant to be idle. Here
// the module's rail goes with it.
static bool sht45BusBegin() {
    sht45RailOn();
    if (!sht45BusIdle()) {
        sht45RailOff();
        return false;
    }
    Wire.begin();
    return true;
}

// Wire.end() clears TWIM0's ENABLE bit and stops there (Wire_nRF52.cpp:141).
// With the peripheral disabled the pads are ordinary GPIO again, which is what
// lets sht45RailOff() park them.
static void sht45BusEnd() {
    Wire.end();
    sht45RailOff();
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

    Serial.printf("SHT45: serial 0x%08lX at 0x%02X, VIN switched from D3, "
                  "rail off between readings\n",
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
// Awake: the module is powered for the 10 ms settle plus the read itself — one
// command byte, a ~12 ms wait and six bytes back — so about 25 ms per cycle,
// drawing its ~180 uA plus 33 uA through the gate pull-up. The CPU sleeps
// through both waits, so that is all the reading costs.
//
// Idle: this is the number the experiment is for. With the rail off and both
// lines parked low, the module should cost nothing, and idle should come back
// to what this board measures without it — 4.3 uA with the radio attached
// (_spec/lessons-learned/cc1101-0901-experimetns.md) — plus the P-FET's
// off-state leakage, budgeted at ~0.1 uA and never measured. The same board
// with the module on a permanent rail idled at 182 uA
// (_spec/lessons-learned/sht45-0902-experimetns.md).
//
// The module's power LED shows which case you are in without a meter: dark
// between cycles, with one brief flash per reading.
//
// Three outcomes are worth telling apart. Idle back near 4.3 uA confirms the
// switch, the parking and the 0.1 uA leakage budget all at once. Idle still
// near 182 uA, with the LED lit throughout, is a rail that never switches off —
// a P-FET fitted with source and drain swapped conducts through its body diode
// whatever D3 does. Anything in between, with the LED dark, is current leaking
// past a switch that does work: the module back-powered through D4/D5, or
// TWIM0 left drawing current after ENABLE is cleared, the same shape of trap as
// QSPI anomaly 122 and SPIM3 anomaly 195 elsewhere in this firmware.
