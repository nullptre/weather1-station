#include <Arduino.h>
#include <Adafruit_TinyUSB.h>

// --- Experiment: periodic low-power sleep ------------------------------------
//
// One cycle = LED on for 1 s, then 10 s asleep, forever.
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

void setup() {
    // The board's initVariant() already configures these three pins as outputs
    // before setup() runs (variants/Seeed_XIAO_nRF52840/variant.cpp:57), but
    // set them explicitly so the sketch does not depend on that.
    pinMode(LED_RED,   OUTPUT);
    pinMode(LED_GREEN, OUTPUT);
    pinMode(LED_BLUE,  OUTPUT);

    // Boot indicator: green while setup() runs. This is the earliest the sketch
    // gets control (the core has already initialised the clocks, USB, etc.), so
    // it covers everything below — most visibly the USB CDC wait. Keep it as
    // the first statement so any code added later to setup() stays covered.
    setLed(false, true, false);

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
    Serial.printf("Sleep experiment: LED on %lu ms, then asleep %lu ms\n",
                  (unsigned long)AWAKE_MS, (unsigned long)SLEEP_MS);

    setLed(false, false, false);  // boot done, LED off
}

void loop() {
    static uint32_t cycle = 0;
    cycle++;

    // Blue, so a cycle is easy to tell apart from the green boot indicator.
    setLed(false, false, true);
    Serial.printf("cycle %lu: awake, LED on\n", (unsigned long)cycle);
    delay(AWAKE_MS);

    setLed(false, false, false);
    Serial.printf("cycle %lu: LED off, sleeping %lu ms\n",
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
}

// Measuring the saving: while the USB cable is plugged in you will NOT see
// low-power numbers. The USB peripheral stays powered and the host sends a
// start-of-frame packet every millisecond, each of which briefly wakes the CPU;
// that alone costs a few mA and dwarfs everything else. Run the board from
// battery to measure the sleep current, where this sketch should land in the
// tens of uA. Two further steps, deliberately left out of this experiment,
// close the gap to single-digit uA for the real transmitter firmware:
//   - put the onboard 2 MB QSPI flash into deep power-down (command 0xB9); it
//     is unused here but still sits in standby drawing ~15 uA;
//   - enable the nRF52840's internal DC/DC regulator (NRF_POWER->DCDCEN = 1),
//     but only after confirming against the XIAO schematic that the required
//     DCC/DEC4 inductors are populated — setting it without them makes the
//     chip's supply unstable.
