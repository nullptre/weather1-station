#include <Arduino.h>
#include <Adafruit_TinyUSB.h>
#include <Adafruit_SPIFlashBase.h>

#include "telemetry.h"  // on-board voltage / temperature / reset-reason readings
#include "cc1101.h"     // 433 MHz radio: one random packet per cycle, then SLEEP

// --- Experiment: periodic low-power sleep ------------------------------------
//
// One cycle = LED on for 1 s, then 10 s asleep, forever. The on-board flash
// chip is sent to deep power-down for the sleep and woken again afterwards,
// where a read proves it survived. The CC1101 puts one packet of random bytes
// on the air in the same awake window and goes back to its own power-down
// state, so the sleeping board can be measured with the radio attached.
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

// --- On-board QSPI flash -----------------------------------------------------
//
// The XIAO nRF52840 carries a 2 MB Puya P25Q16H flash chip wired to the
// nRF52840's QSPI peripheral (the PIN_QSPI_* pins in the board's variant.h).
// Nothing in this sketch stores anything there yet, but the chip powers up in
// standby and stays there, drawing ISB1 = 18 uA typical — on its own nearly
// twice the whole ~10 uA idle budget, and roughly six times what the sleeping
// MCU costs. The datasheet is explicit that simply deselecting the chip is not
// enough: "When CS# goes high, it's only in standby mode not deep power-down
// mode." Only the 0xB9 command drops it to ISB2 = 1.0 uA typical.
//
// Only the transport layer of Adafruit's SPIFlash library is used — raw chip
// commands plus reads — so the SdFat filesystem it can also provide never gets
// compiled in.
static Adafruit_FlashTransport_QSPI flashTransport;  // uses the PIN_QSPI_* pins
static Adafruit_SPIFlashBase flash(&flashTransport);

// The XIAO's chip is not in the library's built-in list (that one only covers
// chips used on Adafruit boards), so hand it over explicitly. P25Q16H is a
// ready-made entry in the library's flash_devices.h.
static const SPIFlash_Device_t FLASH_DEVICES[] = {P25Q16H};

// Chip commands, issued directly, straight out of the flash datasheet.
static const uint8_t FLASH_CMD_DEEP_POWER_DOWN    = 0xB9;
static const uint8_t FLASH_CMD_RELEASE_POWER_DOWN = 0xAB;
static const uint8_t FLASH_CMD_READ_JEDEC_ID      = 0x9F;

// How long the chip needs after 0xAB before it answers again (tRES1 in the
// datasheet, a few microseconds); 100 us is a generous margin.
static const uint32_t FLASH_WAKE_US = 100;

static bool     flash_ok   = false;  // was the chip found during setup()?
static uint32_t flash_size = 0;      // bytes, as reported by the chip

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

// --- Sense-only extras: IMU and microphone -----------------------------------
//
// This is the "Sense" board, which carries two chips the plain XIAO does not: an
// LSM6DS3TR-C 6-axis IMU and an MSM261D3526H1CPM PDM microphone. This firmware
// uses neither, and neither switches itself off.
//
// Each chip's supply comes straight off a GPIO pin — there is no load switch in
// between. Zephyr's board definition for this same hardware spells the topology
// out (zephyr/boards/seeed/xiao_ble/xiao_ble_nrf52840_sense.dts):
//
//   lsm6ds3tr-c-en        { enable-gpios = <&gpio1 8  (NRF_GPIO_DRIVE_S0H1 | GPIO_ACTIVE_HIGH)>;
//                           startup-delay-us = <3000>; };
//   msm261d3526hicpm-c-en { enable-gpios = <&gpio1 10 (NRF_GPIO_DRIVE_S0H1 | GPIO_ACTIVE_HIGH)>; };
//
// Two things follow. ACTIVE_HIGH means LOW is off. And the high-drive "1" side
// (S0H1 = standard drive for 0, high drive for 1) is only needed because the pin
// has to source the chip's entire supply current — which confirms the pin *is*
// the rail, not an enable input into a switch. The core's own PDM driver agrees
// on the polarity: PDM::begin() drives the pin HIGH
// (libraries/PDM/src/PDM.cpp:132) and PDM::end() drives it LOW (:165).
//
// The board's initVariant() configures the LEDs, VBAT_ENABLE, the charge-current
// pin and QSPI CS, but never touches these two
// (variants/Seeed_XIAO_nRF52840_Sense/variant.cpp:58). They therefore keep the
// nRF52840's GPIO reset state — input, input buffer disconnected, no pull — so
// both supply rails are left floating and each chip sits on an undriven rail in
// an undefined state. Driving the pins LOW ties those rails to ground, which is
// the only state in which the chips are unambiguously off and drawing nothing.
//
// Calling this once is enough: nothing here ever turns them back on, so it does
// not belong in the per-cycle sleep path. It is called at the top of setup()
// because that is the earliest the sketch gets control — initVariant() has
// already run by then, so the rails cannot be grounded any sooner than this.
//
// Note that PIN_LSM6DS3TR_C_POWER and PIN_PDM_PWR are defined by all four XIAO
// nRF52840 variant headers, Sense and non-Sense alike, so the presence of the
// define says nothing about whether the chips are actually populated. On a
// non-Sense board P1.08 and P1.10 are simply not routed anywhere and this
// becomes a harmless no-op driving two unconnected pins.
//
// If the IMU is ever wanted: drive the pin HIGH and wait ~3 ms before talking to
// it (the startup-delay-us above). Arduino's pinMode(OUTPUT) selects standard
// drive rather than the S0H1 Zephyr uses, which is worth remembering if the
// rail turns out not to come up cleanly.
//
// --- NOT YET VERIFIED: grounding the rail could cost current, not save it ----
//
// This is the one way this whole function could backfire, and it has not been
// checked against the XIAO schematic. Read this before trusting any measurement.
//
// The IMU hangs off the internal Wire1 bus — P0.07 (SDA), P0.27 (SCL) — and an
// I2C bus needs pull-up resistors somewhere. Where their top end is tied decides
// whether grounding the supply rail is free:
//
//   - Pull-ups tied to the switched 6D_PWR net — the normal way to build a
//     power-gated I2C sensor. They lose their supply along with the chip, so
//     nothing flows anywhere and this function is free, as intended.
//
//   - Pull-ups tied to permanent 3V3 — then grounding the rail opens a DC path
//     that did NOT exist while it floated:
//
//         3V3 -> pull-up -> IMU SDA/SCL pin -> its internal ESD clamp diode
//             -> the IMU VDD net -> our GPIO, now holding that net at 0 V
//
//     With typical 4.7k-10k pull-ups that is roughly 250-550 uA per line, and
//     both lines idle high, so call it 0.5-1 mA. That would not merely cancel
//     the saving, it would dwarf the entire ~10 uA idle budget by two orders of
//     magnitude — the same size of mistake as leaving QSPI enabled.
//
// Seeed almost certainly did the first one; the second would be a design error
// on a board marketed on its standby current. But "almost certainly" is not a
// measurement, and the downside is big enough to be worth ten minutes with a
// meter.
//
// HOW TO TEST — needs a meter in series with the supply, running on battery
// with USB unplugged (see the measurement note at the end of this file; on USB
// the numbers are meaningless):
//
//   1. Build as-is, measure the sleep current.  -> rails GROUNDED
//   2. Rebuild with -DSENSE_CHIPS_POWER_OFF=0,
//      measure again.                           -> rails FLOATING (the old
//                                                  pre-change behaviour)
//   3. Compare. The boot log prints which mode the running build is in, so a
//      saved log always says which number is which.
//
//        step 1 LOWER  -> expected. Pull-ups are on the switched net. Done.
//        step 1 HIGHER -> the pull-ups are on permanent 3V3 and this function
//                         is costing current rather than saving it.
//
// If it comes out the wrong way, the fix is NOT to go back to floating —
// floating is its own undefined state, and in that topology the pull-ups
// parasitically power the IMU through those same ESD diodes anyway, just at a
// degraded voltage. The option to measure instead is driving the rail HIGH: the
// IMU is then properly powered and sits in its register default, which is
// power-down, while the pull-ups see roughly equal voltage on both ends and
// stop conducting into the diodes. A few uA of a properly powered, idle chip
// can easily beat a milliamp of diode current. Decide that with the meter.
//
// Set to 0 to build the step-2 comparison case above.
#ifndef SENSE_CHIPS_POWER_OFF
#define SENSE_CHIPS_POWER_OFF 1
#endif

static void senseChipsPowerOff() {
#if SENSE_CHIPS_POWER_OFF
    pinMode(PIN_LSM6DS3TR_C_POWER, OUTPUT);
    digitalWrite(PIN_LSM6DS3TR_C_POWER, LOW);  // LSM6DS3TR-C IMU (P1.08)

    pinMode(PIN_PDM_PWR, OUTPUT);
    digitalWrite(PIN_PDM_PWR, LOW);            // PDM microphone  (P1.10)
#endif
}

// Put the flash chip to sleep, then switch off the QSPI peripheral that talks
// to it. The order matters: 0xB9 has to reach the chip while the bus is still
// alive. Ending the transport calls nrfx_qspi_uninit(), which deactivates and
// disables QSPI — and that path also applies Nordic's workaround for nRF52840
// anomaly 122, where a QSPI block that has been activated once keeps drawing
// current even after being disabled. The workaround is the undocumented
// register poke in nrf_qspi_disable() (nordic/nrfx/hal/nrf_qspi.h:669); it is
// the single largest saving here, worth roughly 630 uA against ~10 uA without
// it, i.e. two orders of magnitude.
//
// Both halves are needed and neither substitutes for the other: 0xB9 puts the
// flash chip to sleep, nrfx_qspi_uninit() puts the nRF52840's controller to
// sleep. Skipping either one on its own blows the idle budget.
static void flashSleep() {
    flashTransport.runCommand(FLASH_CMD_DEEP_POWER_DOWN);
    flashTransport.end();
}

// --- Waking the chip, and why that cannot go through the QSPI peripheral -----
//
// The QSPI peripheral cannot be activated while the flash is in deep
// power-down. nrfx_qspi_init() finishes by triggering TASKS_ACTIVATE and
// waiting for EVENTS_READY (nrfx_qspi.c:156,160), and activating makes the
// peripheral read the chip's status register. A sleeping chip answers nothing,
// so STATUS.SREG reads 0xFF, its write-in-progress bit looks permanently set,
// EVENTS_READY never fires, and nrfx_qspi_init() returns NRFX_ERROR_TIMEOUT.
// Every command issued afterwards times out too.
//
// So 0xAB, the one command that ends deep power-down, cannot be carried by the
// transport that needs it, and nothing but losing power clears the state. It
// goes over plain GPIO instead: NOR flash has no minimum clock frequency, so
// bit-banged single-line SPI is enough, once per wake-up.
//
// Why not the peripheral's own DPM feature, and why not 0xAB before
// TASKS_ACTIVATE: both were measured, both fail. See §3c of
// _spec/lessons-learned/power-budget-and-onboard-telemetry.md.

// The idle state the flash expects before a transfer: deselected, clock low,
// and WP#/HOLD# released high so the chip is neither write-protected nor
// paused. IO1 (the chip's output) is left alone — nothing is read back here.
//
// flashTransport.begin() takes these pins over again afterwards, and the levels
// left behind when it releases them are a defined, non-floating state, which is
// what the idle-current budget wants anyway.
static void flashBitBangBegin() {
    pinMode(PIN_QSPI_CS, OUTPUT);
    digitalWrite(PIN_QSPI_CS, HIGH);
    pinMode(PIN_QSPI_SCK, OUTPUT);
    digitalWrite(PIN_QSPI_SCK, LOW);
    pinMode(PIN_QSPI_IO0, OUTPUT);   // SI, the chip's input
    digitalWrite(PIN_QSPI_IO0, LOW);
    pinMode(PIN_QSPI_IO2, OUTPUT);   // WP#
    digitalWrite(PIN_QSPI_IO2, HIGH);
    pinMode(PIN_QSPI_IO3, OUTPUT);   // HOLD#
    digitalWrite(PIN_QSPI_IO3, HIGH);
}

// One byte, most significant bit first, SPI mode 0: the clock idles low and the
// chip samples SI on the rising edge. The microsecond delays are pure
// generosity — the chip has no minimum clock rate, so the whole byte costs
// about 16 us and happens once per wake-up.
static void flashBitBangByte(uint8_t value) {
    for (int8_t bit = 7; bit >= 0; bit--) {
        digitalWrite(PIN_QSPI_IO0, (value >> bit) & 1);
        delayMicroseconds(1);
        digitalWrite(PIN_QSPI_SCK, HIGH);
        delayMicroseconds(1);
        digitalWrite(PIN_QSPI_SCK, LOW);
    }
}

// Send 0xAB over GPIO. Harmless on an already-awake chip, where 0xAB does
// nothing, so this needs no knowledge of what state the chip is in — which
// matters at boot, where a reset tells us nothing about the flash.
static void flashReleaseDeepPowerDown() {
    flashBitBangBegin();
    digitalWrite(PIN_QSPI_CS, LOW);
    delayMicroseconds(1);
    flashBitBangByte(FLASH_CMD_RELEASE_POWER_DOWN);
    delayMicroseconds(1);
    digitalWrite(PIN_QSPI_CS, HIGH);
}

// Wake the chip, then bring the QSPI peripheral back up — in that order, and
// with the chip's wake-up time honoured in between, because the peripheral
// polls the chip's status register as part of activating and the chip has to be
// answering by then.
static void flashWake() {
    flashReleaseDeepPowerDown();
    delayMicroseconds(FLASH_WAKE_US);
    flashTransport.begin();
}

// Show that the chip really came back: ask for its JEDEC id, then read a few
// bytes from a random address. The id is the actual proof of life — an unused
// chip reads as 0xFF everywhere, so all-FF data is expected and fine; what the
// read adds is that addressing and the data path work too.
static void flashVerify(uint32_t cycle) {
    // Whether the transfer happened at all has to be checked separately from
    // what it returned. A failed nrfx transfer returns early without touching
    // the buffer, so an unchecked call reports whatever the buffer held before
    // — which reads as a plausible-looking all-zero JEDEC id and hides the real
    // failure. STATUS is printed because it names the cause directly: SREG 0xFF
    // with READY clear is the peripheral timing out against a chip that is not
    // answering.
    uint8_t id[3] = {0, 0, 0};
    if (!flashTransport.readCommand(FLASH_CMD_READ_JEDEC_ID, id, sizeof(id))) {
        Serial.printf("cycle %lu: flash did not answer, QSPI transfer failed "
                      "(STATUS 0x%08lX)\n",
                      (unsigned long)cycle, (unsigned long)NRF_QSPI->STATUS);
        return;
    }

    // Check the id before reading anything. A chip that is missing, still
    // asleep or otherwise not answering reads back as all 0xFF (or all 0x00),
    // and readBuffer() would then spin forever in the library's "wait until
    // ready" loop (Adafruit_SPIFlashBase.cpp:319) waiting for a status byte
    // that never clears. Report and skip instead of hanging the firmware.
    //
    // The id is re-read and reported every cycle rather than trusted from
    // setup(): it is the cheap way to see, from a serial monitor attached at
    // any time, whether the chip really is coming back after each sleep.
    if (!flash_ok || id[0] == 0x00 || id[0] == 0xFF) {
        Serial.printf("cycle %lu: flash unusable (detected at boot: %s, JEDEC %02X%02X%02X)\n",
                      (unsigned long)cycle, flash_ok ? "yes" : "no",
                      id[0], id[1], id[2]);
        return;
    }

    uint8_t buf[8];
    const uint32_t addr = (uint32_t)random(0, (long)(flash_size - sizeof(buf)));
    const uint32_t got  = flash.readBuffer(addr, buf, sizeof(buf));

    Serial.printf("cycle %lu: flash awake, JEDEC %02X%02X%02X, read %lu B @ 0x%06lX:",
                  (unsigned long)cycle, id[0], id[1], id[2],
                  (unsigned long)got, (unsigned long)addr);
    for (size_t i = 0; i < sizeof(buf); i++) {
        Serial.printf(" %02X", buf[i]);
    }
    Serial.println();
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
    // pull-up test documented at the function.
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
    Serial.printf("Sleep experiment: LED on %lu ms, one radio packet, "
                  "then asleep %lu ms\n",
                  (unsigned long)AWAKE_MS, (unsigned long)SLEEP_MS);

    // Reported rather than done here: senseChipsPowerOff() already ran at the
    // top of setup(), long before this serial port was usable. Which of the two
    // modes the build is in gets printed so that a saved log always identifies
    // the measurement it belongs to — see the pull-up test above.
#if SENSE_CHIPS_POWER_OFF
    Serial.println("Sense IMU + mic: supply rails GROUNDED (P1.08, P1.10 driven LOW)");
#else
    Serial.println("Sense IMU + mic: supply rails FLOATING "
                   "(SENSE_CHIPS_POWER_OFF=0, pull-up comparison build)");
#endif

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

    // Wake the chip before probing it. A reset — including the one at the end
    // of every firmware upload — does not power-cycle the flash, so if the
    // previous run left it in deep power-down it is still asleep right here,
    // and the QSPI peripheral cannot even be activated against a sleeping chip.
    // flashWake() handles that; see the deadlock it works around, above.
    flashWake();

    // Identify the flash chip once. begin() reads its JEDEC id, resets it, and
    // sets the chip's quad-enable bit if it is not set yet. That bit lives in a
    // non-volatile status register, but the library checks it first and only
    // writes when it is clear (Adafruit_SPIFlashBase.cpp:215), so it costs at
    // most one register write in the chip's lifetime, not one per wake-up.
    // (begin() starts the transport again itself; nrfx_qspi_init() returns
    // straight away when the peripheral is already up, so that is a no-op.)
    flash_ok = flash.begin(FLASH_DEVICES, sizeof(FLASH_DEVICES) / sizeof(FLASH_DEVICES[0]));
    if (flash_ok) {
        flash_size = flash.size();
        Serial.printf("QSPI flash: JEDEC ID 0x%06lX, %lu bytes\n",
                      (unsigned long)flash.getJEDECID(), (unsigned long)flash_size);
    } else {
        Serial.println("QSPI flash: not detected, flash steps will be skipped");
    }

    // Reset the radio, load its 433 MHz configuration and leave it asleep.
    // Done once: the configuration survives the CC1101's own SLEEP state, so a
    // cycle only has to wake the chip, not set it up again. A missing or
    // unwired module is reported and then skipped, never waited on.
    cc1101Begin();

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

    // One packet of random bytes on 433.92 MHz, then the radio puts itself
    // back into its ~0.2 uA power-down state for the rest of the cycle. It
    // returns there on every path, including the failure ones.
    cc1101SendRandomPacket(cycle);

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
}

// Wear: this cycle is harmless to the flash. Wear-out in NOR flash comes from
// erase/program cycles (roughly 100k per sector for this chip); reading does
// not wear the array, and entering or leaving deep power-down is not a wear
// mechanism at all and has no cycle limit. Only writes would need rationing.
//
// Measuring the saving: while the USB cable is plugged in you will NOT see
// low-power numbers. The USB peripheral stays powered and the host sends a
// start-of-frame packet every millisecond, each of which briefly wakes the CPU;
// that alone costs a few mA and dwarfs everything else. Run the board from
// battery to measure the sleep current.
//
// The Sense board's IMU and microphone are now switched off in setup(); see
// senseChipsPowerOff() above. How much that is worth is still unmeasured, and
// it cannot be predicted from a datasheet: the saving is not the difference
// between "powered" and "powered down", it is the difference between grounded
// and the undefined floating-rail state the pins were left in before, which
// only a meter can settle. That function carries the step-by-step A/B procedure
// for measuring it, along with the one unverified schematic detail that could
// make the result come out backwards. Do that test before trusting the number.
//
// One further step is still deliberately left out: enabling the nRF52840's
// internal DC/DC regulator (NRF_POWER->DCDCEN = 1), but only after confirming
// against the XIAO schematic that the required DCC/DEC4 inductors are populated
// — setting it without them makes the supply unstable. It mostly helps the
// active current, not sleep.
//
// The telemetry printed each cycle costs nothing worth counting against that
// budget; see the note at the end of telemetry.cpp.
