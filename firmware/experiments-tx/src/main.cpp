#include <Arduino.h>
#include <Adafruit_TinyUSB.h>

#include "telemetry.h"  // on-board voltage / temperature / reset-reason readings
#include "cc1101.h"     // 433 MHz radio: one random packet per cycle, then SLEEP
#include "flash.h"      // on-board QSPI flash: deep power-down across the sleep
#include "sense.h"      // Sense-only IMU + microphone, held off at their rails
#include "sht45.h"      // I2C temperature/humidity sensor: one reading per cycle
#include "pack.h"       // battery pack voltage, through the divider on D1

// --- Experiment: periodic low-power sleep ------------------------------------
//
// One cycle = LED on for 1 s, then 10 s asleep, forever. The on-board flash
// chip is sent to deep power-down for the sleep and woken again afterwards,
// where a read proves it survived. The SHT45 is read once and the CC1101 puts
// one packet of random bytes on the air in the same awake window, each going
// back to its own low-power state afterwards, so the sleeping board can be
// measured with the radio and the sensor attached.
//
// "Asleep" here is the nRF52840's System ON low-power mode: the CPU is halted
// with a WFE instruction and only the 32.768 kHz RTC keeps ticking so it can be
// woken again. RAM, peripherals and all variables survive, and execution simply
// continues at the next line. The deeper System OFF mode (~1 uA, see
// systemOff() in the core's cores/nRF5/wiring.c:128) is not usable here: it can
// only be left through a reset or a pin change, never a timer, and it restarts
// the sketch from setup() instead of resuming.
static const uint32_t AWAKE_MS = 1000;   // LED on
static const uint32_t SLEEP_MS = 10000;  // asleep, LED off

// The XIAO nRF52840's "LED_BUILTIN" is one of three separate LEDs (red, green,
// blue) behind a single lens, so a color is just a mix of the three channels.
// They share a common anode on 3V3, i.e. they are active LOW: pulling a pin low
// lights that channel, hence the inverted logic below.
//
// This uses digitalWrite() rather than the analogWrite() of the previous blink
// sketch, and that matters for a sleep experiment: analogWrite() hands the pin
// to a HardwarePWM instance and leaves the PWM peripheral running afterwards
// (cores/nRF5/wiring_analog.cpp:69). A running PWM keeps requesting the 16 MHz
// high-frequency clock, so the chip would never reach a low-power state even
// while the CPU is stopped. A pin driven by digitalWrite() holds its level with
// no clock and no peripheral running at all.
static void setLed(bool red, bool green, bool blue) {
    digitalWrite(LED_RED,   red   ? LOW : HIGH);
    digitalWrite(LED_GREEN, green ? LOW : HIGH);
    digitalWrite(LED_BLUE,  blue  ? LOW : HIGH);
}

// Two blinks, used to acknowledge a step of the cycle that worked: blue for a
// sensor reading, green for a packet that made it onto the air. The LED is
// already solid green for the awake window, so a blink can only be seen as a
// gap in that green — each pulse goes dark first and lights up again — and the
// green is restored at the end, leaving the LED exactly as it was found. The
// four pauses stretch the awake window by about half a second per pair.
static const uint32_t BLINK_MS = 120;
static const uint32_t BEFORE_BLINKS_MS = 700;

static void blinkTwice(bool red, bool green, bool blue) {
    delay(BEFORE_BLINKS_MS);
    for (uint8_t i = 0; i < 2; i++) {
        setLed(false, false, false);
        delay(BLINK_MS);
        setLed(red, green, blue);
        delay(BLINK_MS);
    }
    setLed(false, false, false);  // back to the awake window's green
}

void setup() {
    // The board's initVariant() already configures these three pins as outputs
    // before setup() runs (variants/Seeed_XIAO_nRF52840_Sense/variant.cpp:58),
    // but set them explicitly so the sketch does not depend on that.
    pinMode(LED_RED,   OUTPUT);
    pinMode(LED_GREEN, OUTPUT);
    pinMode(LED_BLUE,  OUTPUT);

    // Boot indicator while setup() runs. This is the earliest the sketch
    // gets control (the core has already initialised the clocks, USB, etc.), so
    // it covers everything below — most visibly the USB CDC wait. Keep it as
    // the first statement so any code added later to setup() stays covered.
    setLed(false, false, true);

    // Ground the IMU and microphone supply rails before anything else runs.
    // They are floating until this point, which is the one state the board
    // documentation warns costs real standby current. Deliberately a no-op when
    // built with -DSENSE_CHIPS_POWER_OFF=0, which is the comparison case for the
    // pull-up test documented in sense.cpp.
    senseChipsPowerOff();

    // Not needed here: we build with CFG_DEBUG=1 (see platformio.ini), and at
    // that level the core already runs `if(!Serial) Serial.begin(115200);`
    // before calling setup() (cores/nRF5/main.cpp:57), so the USB CDC
    // interface is registered for us.
    // Use #if CFG_DEBUG to disable debugging code. Exception: Serial.println() is
    // safe to use in any case because it already has a guard when the serial is turned off:
    // println() → Print::print() → write() → isValid() is false → returns 0. Same guard in read() (returns -1), peek() (-1), flush() (returns), availableForWrite() (0), available() (0), operator bool() (false).

    // USB CDC: wait (briefly) for the host to open the port, otherwise the
    // first messages are printed before the monitor attaches and are lost.
    // Bounded so the board still runs standalone on battery.
    while (!Serial && millis() < 5000) {
        delay(10);
    }

    Serial.println("Weather station starting");
    Serial.printf("Sleep experiment: LED on %lu ms, one sensor reading, "
                  "one radio packet, then asleep %lu ms\n",
                  (unsigned long)AWAKE_MS, (unsigned long)SLEEP_MS);

    // Reported rather than done here: senseChipsPowerOff() already ran at the
    // top of setup(), long before this serial port was usable.
    senseChipsReport();

    // random() is a deterministic pseudo-random sequence: without a seed every
    // reset would read the same addresses. A0 (= D0) is left unconnected, so
    // its floating ADC reading is noisy enough to vary the sequence per boot.
    //
    // This has to happen before telemetryBegin(): that call switches the ADC to
    // 16x oversampling, and averaging is exactly what removes the noise on a
    // floating pin that the seed depends on.
    randomSeed(analogRead(A0));

    // Configure the ADC for rail readings, calibrate it, and print the boot
    // summary (reset reason, rail voltage, die temperature, USB).
    telemetryBegin();

    // The pack's own voltage, ahead of the regulator. Reads through the ADC
    // configuration telemetryBegin() has just set up.
    packBegin();

    // Wake the on-board flash and identify it once, printing what it found. A
    // missing chip is reported and then skipped, never waited on.
    flashBegin();

    // Reset the radio, load its 433 MHz configuration and leave it asleep.
    // Done once: the configuration survives the CC1101's own SLEEP state, so a
    // cycle only has to wake the chip, not set it up again. A missing or
    // unwired module is reported and then skipped, never waited on.
    cc1101Begin();

    // Power the temperature/humidity module through its D3 rail switch,
    // identify the sensor, and leave the module unpowered again. A missing or
    // unwired module, or a rail that does not come up, is reported and then
    // skipped, never waited on.
    sht45Begin();

    setLed(false, false, false);  // boot done, LED off
    flashSleep();                 // enter loop() in the same state a cycle ends in
}

void loop() {
    static uint32_t cycle = 0;
    cycle++;

    // Another color, so a cycle is easy to tell apart from the boot indicator.
    setLed(false, true, false);
    Serial.printf("cycle %lu: awake, LED on\n", (unsigned long)cycle);

    flashWake();
    flashVerify(cycle);
    setLed(false, false, false);

    // One temperature and humidity reading, printed to the serial log, with the
    // module's rail and the I2C peripheral switched off again either way. Two
    // blue blinks report that the sensor answered and its data passed the
    // checksum, so a run can be followed on battery with no serial monitor
    // attached. Read before the radio, which is the order a real transmitter
    // needs: measure first, then put the measurement on the air.
    if (sht45Read(cycle)) {
        blinkTwice(false, false, true);
    }

    // One packet of random bytes on 433.92 MHz, then the radio puts itself
    // back into its ~0.2 uA power-down state for the rest of the cycle. It
    // returns there on every path, including the failure ones. Two green
    // blinks report that the packet actually went out; a cycle that stays
    // solid green is one where the radio was absent or the send failed.
    if (cc1101SendRandomPacket(cycle)) {
        blinkTwice(false, true, false);
    }

    delay(AWAKE_MS);

    // Blink the rail voltage out on the LED. Debug builds only: an LED costs
    // roughly a milliamp while lit, two orders of magnitude above the idle
    // budget, so it is not something a battery build should spend current on.
#if CFG_DEBUG
    telemetryVisualizeLed();
#endif

    setLed(false, false, false);
    flashSleep();
    Serial.printf("cycle %lu: LED off, flash in deep power-down, sleeping %lu ms\n",
                  (unsigned long)cycle, (unsigned long)SLEEP_MS);
    Serial.flush();  // push the line out over USB before the CPU stops

    const uint32_t sleep_start = millis();

    // This delay() is the whole point of the experiment. On this core loop()
    // runs as a FreeRTOS task and delay() is vTaskDelay() (cores/nRF5/delay.c:34),
    // so the task *blocks* instead of spinning. With no task left to run, and
    // because FreeRTOS is built with configUSE_TICKLESS_IDLE=1
    // (cores/nRF5/freertos/config/FreeRTOSConfig.h:52), the idle task stops the
    // periodic tick interrupt, arms RTC1's COMPARE0 for the wake-up time and
    // executes WFE until it fires
    // (freertos/portable/CMSIS/nrf52/port_cmsis_systick.c:129-213). The CPU is
    // therefore genuinely stopped for the whole 10 s. Writing this as a busy
    // wait such as `while (millis() - t < SLEEP_MS) {}` would instead keep the
    // core running flat out at ~5 mA the entire time.
    //
    // The RTC counter is 24 bits at 1024 ticks/s, so a single sleep can span up
    // to ~4.5 hours; 10 s is one uninterrupted sleep, not 10 one-second naps.
    delay(SLEEP_MS);

    // millis() is derived from the FreeRTOS tick, and the tickless idle code
    // corrects that tick from the RTC after waking, so this measured duration
    // is real elapsed time and should read very close to SLEEP_MS.
    Serial.printf("cycle %lu: woke up after %lu ms\n",
                  (unsigned long)cycle, (unsigned long)(millis() - sleep_start));

    telemetryReport(cycle);
    packReport(cycle);
}

// Measuring the saving: while the USB cable is plugged in you will NOT see
// low-power numbers. The USB peripheral stays powered and the host sends a
// start-of-frame packet every millisecond, each of which briefly wakes the CPU;
// that alone costs a few mA and dwarfs everything else. Run the board from
// battery to measure the sleep current.
//
// With the SHT45 module attached, its VIN is switched from D3 and powered only
// for the ~25 ms of each reading, so idle should come back to the board's own
// figure rather than the module's ~180 uA. The note at the end of sht45.cpp
// has the numbers to compare against and what each different result means.
//
// The pack voltage divider on D1 draws ~0.5 uA of its own, continuously and
// straight from the pack, ahead of the regulator: a meter in the pack lead
// counts it, a meter in the 3V3 feed never sees it.
//
// The Sense board's IMU and microphone are switched off in setup(); see
// senseChipsPowerOff() in sense.cpp. How much that is worth is still unmeasured,
// and it cannot be predicted from a datasheet: the saving is not the difference
// between "powered" and "powered down", it is the difference between grounded
// and the undefined floating-rail state an unconfigured pin leaves behind, which
// only a meter can settle. sense.cpp carries the step-by-step A/B procedure for
// measuring it, along with the one unverified schematic detail that could make
// the result come out backwards. Do that test before trusting the number.
//
// One further step is still deliberately left out: enabling the nRF52840's
// internal DC/DC regulator (NRF_POWER->DCDCEN = 1), but only after confirming
// against the XIAO schematic that the required DCC/DEC4 inductors are populated
// — setting it without them makes the supply unstable. It mostly helps the
// active current, not sleep.
//
// The telemetry printed each cycle costs nothing worth counting against that
// budget; see the note at the end of telemetry.cpp.
