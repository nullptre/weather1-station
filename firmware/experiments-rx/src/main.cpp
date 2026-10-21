#include <Arduino.h>
#include <Adafruit_TinyUSB.h>

#include "telemetry.h"  // on-board voltage / temperature / reset-reason readings
#include "cc1101.h"     // 433 MHz radio: one receive window per cycle, then SLEEP
#include "epaper.h"     // Waveshare 4.2-inch panel: the receiver's whole UI
#include "flash.h"      // on-board QSPI flash: deep power-down across the sleep
#include "sense.h"      // Sense-only IMU + microphone, held off at their rails

// --- Receiver experiment: listen, report, sleep -------------------------------
//
// One cycle = a 100 ms receive window on 433.92 MHz, a line of diagnostics over
// USB, then ~10 s asleep. Every sixteenth cycle or so the e-paper panel is
// refreshed as well, which is as often as its 180 s minimum interval allows.
// The panel works through four scenes, two carrying the same numbers and two
// deliberately empty; updateDisplay() has the sequence and what each scene is
// for.
//
// What each part of a cycle is here to prove:
//
//   The radio arms, hears, and gets back to SLEEP. A window that catches
//   nothing still reports the channel's noise floor, which is the reading that
//   says the receiver is genuinely listening rather than merely not crashing.
//   Catching an actual packet is the rarer event — see the note on capture
//   probability at the end of this file.
//
//   The panel is an SSD1683 and the hand-written driver speaks its language.
//   The failure mode this is looking for is silent: a wrong controller
//   sequence leaves the panel blank and reports no error at all. Two of the
//   four scenes are blank on purpose, so an empty white screen proves nothing
//   by itself — the all-black scene is the one a broken sequence cannot fake.
//
//   The flash chip and the two Sense chips stay out of the way, so the sleeping
//   board's idle current can be measured with everything attached.
//
// There is no I2C bus here and there must not be: D5 is a hardware I2C pad and
// carries the panel's DC line, so a Wire.begin() anywhere in this build would
// reconfigure it out from under the display driver (_spec/receiver-wiring.md).
//
// "Asleep" here is the nRF52840's System ON low-power mode: the CPU is halted
// with a WFE instruction and only the 32.768 kHz RTC keeps ticking so it can be
// woken again. RAM, peripherals and all variables survive, and execution simply
// continues at the next line. The deeper System OFF mode (~1 uA, see
// systemOff() in the core's cores/nRF5/wiring.c:128) is not usable here: it can
// only be left through a reset or a pin change, never a timer, and it restarts
// the sketch from setup() instead of resuming.
static const uint32_t AWAKE_MS    = 1000;   // LED on
static const uint32_t SLEEP_MS    = 10000;  // asleep, LED off
static const uint32_t RX_WINDOW_MS = 100;   // radio armed and listening

// The XIAO nRF52840's "LED_BUILTIN" is one of three separate LEDs (red, green,
// blue) behind a single lens, so a color is just a mix of the three channels.
// They share a common anode on 3V3, i.e. they are active LOW: pulling a pin low
// lights that channel, hence the inverted logic below.
//
// This uses digitalWrite() rather than analogWrite(), and that matters for a
// sleep experiment: analogWrite() hands the pin to a HardwarePWM instance and
// leaves the PWM peripheral running afterwards
// (cores/nRF5/wiring_analog.cpp:69). A running PWM keeps requesting the 16 MHz
// high-frequency clock, so the chip would never reach a low-power state even
// while the CPU is stopped. A pin driven by digitalWrite() holds its level with
// no clock and no peripheral running at all.
static void setLed(bool red, bool green, bool blue) {
    digitalWrite(LED_RED,   red   ? LOW : HIGH);
    digitalWrite(LED_GREEN, green ? LOW : HIGH);
    digitalWrite(LED_BLUE,  blue  ? LOW : HIGH);
}

// Two blinks, used to acknowledge a step of the cycle that worked: green for a
// packet the receive window actually caught. The LED is already solid green for
// the awake window, so a blink can only be seen as a gap in that green — each
// pulse goes dark first and lights up again — and the green is restored at the
// end, leaving the LED exactly as it was found. The four pauses stretch the
// awake window by about half a second per pair.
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

// --- What the panel gets to say -----------------------------------------------
//
// Everything since boot, kept here rather than in the radio driver: the driver
// reports one window and forgets it, and which of those windows are worth
// remembering is this experiment's business, not the radio's.
static struct {
    uint32_t windows;       // receive windows opened
    uint32_t heard;         // windows that produced a packet
    uint32_t crc_failures;  // of those, how many arrived corrupted
    bool     have_packet;
    uint32_t packet_cycle;  // cycle the last packet arrived in
    uint8_t  packet_len;
    bool     packet_crc_ok;
    int16_t  packet_rssi;
    uint8_t  packet_lqi;
    uint8_t  packet_head[8];
    uint8_t  packet_head_len;
    bool     have_noise;
    int16_t  noise_dbm;
} stats;

static void recordWindow(uint32_t cycle, const Cc1101Rx &rx) {
    stats.windows++;
    if (rx.noise_valid) {
        stats.have_noise = true;
        stats.noise_dbm  = rx.noise_dbm;
    }
    if (!rx.packet) {
        return;
    }

    stats.heard++;
    if (!rx.crc_ok) {
        stats.crc_failures++;
    }
    stats.have_packet    = true;
    stats.packet_cycle   = cycle;
    stats.packet_len     = rx.length;
    stats.packet_crc_ok  = rx.crc_ok;
    stats.packet_rssi    = rx.rssi_dbm;
    stats.packet_lqi     = rx.lqi;
    stats.packet_head_len = rx.length < sizeof(stats.packet_head)
                                ? rx.length
                                : (uint8_t)sizeof(stats.packet_head);
    memcpy(stats.packet_head, rx.payload, stats.packet_head_len);
}

// The panel is 42 characters wide in the font the display driver carries, so
// every line below is composed to fit rather than trimmed to fit. The width is
// spent on separating the fields inside a line rather than on longer text: a
// reading is easier to find by its own column than by reading along the row.
static const uint8_t SCENE_LINES = 12;

// Compose the scene and return its lines. The storage is static, so the result
// stays valid for the caller to hand straight to the display driver.
static const char *const *composeScene(uint32_t cycle) {
    static char text[SCENE_LINES][43];
    static const char *lines[SCENE_LINES];

    const uint16_t mv       = readVddMillivolts();
    const int16_t  deci_c   = (int16_t)(readDieTemperatureC() * 10.0f);
    const uint32_t up_s     = millis() / 1000;

    snprintf(text[0], sizeof(text[0]), "RX EXPERIMENT          cycle %lu",
             (unsigned long)cycle);
    snprintf(text[1], sizeof(text[1]), "windows %lu          heard %lu",
             (unsigned long)stats.windows, (unsigned long)stats.heard);
    if (stats.have_noise) {
        snprintf(text[2], sizeof(text[2]), "noise floor %d dBm", stats.noise_dbm);
    } else {
        snprintf(text[2], sizeof(text[2]), "noise floor not read yet");
    }

    if (stats.have_packet) {
        snprintf(text[3], sizeof(text[3]), "last packet in cycle %lu",
                 (unsigned long)stats.packet_cycle);
        snprintf(text[4], sizeof(text[4]), " %u B      CRC %s      LQI %u",
                 stats.packet_len, stats.packet_crc_ok ? "ok" : "BAD",
                 stats.packet_lqi);
        snprintf(text[5], sizeof(text[5]), " RSSI %d dBm", stats.packet_rssi);
        char *cursor = text[6];
        size_t left  = sizeof(text[6]);
        for (uint8_t i = 0; i < stats.packet_head_len; i++) {
            const int written = snprintf(cursor, left, " %02X", stats.packet_head[i]);
            if (written < 0 || (size_t)written >= left) {
                break;  // snprintf reports what it wanted, not what it wrote
            }
            cursor += written;
            left   -= written;
        }
        if (stats.packet_head_len == 0) {
            snprintf(text[6], sizeof(text[6]), " (empty payload)");
        }
        snprintf(text[7], sizeof(text[7]), "CRC failures %lu",
                 (unsigned long)stats.crc_failures);
    } else {
        snprintf(text[3], sizeof(text[3]), "no packet heard yet");
        snprintf(text[4], sizeof(text[4]), "a 100 ms window catches");
        snprintf(text[5], sizeof(text[5]), "about 1 percent of a");
        snprintf(text[6], sizeof(text[6]), "transmitter's 11.5 s cycle");
        text[7][0] = '\0';
    }

    snprintf(text[8], sizeof(text[8]), "rail %u.%03u V          die %d.%u C",
             mv / 1000, mv % 1000, deci_c / 10,
             (unsigned)(deci_c < 0 ? -deci_c : deci_c) % 10);
    snprintf(text[9], sizeof(text[9]), "vdd min %u       max %u mV",
             vddMinMillivolts(), vddMaxMillivolts());
    snprintf(text[10], sizeof(text[10]), "up %lu h %lu m %lu s",
             (unsigned long)(up_s / 3600), (unsigned long)((up_s / 60) % 60),
             (unsigned long)(up_s % 60));
    snprintf(text[11], sizeof(text[11]), "USB %s", usbPowered() ? "connected" : "absent");

    for (uint8_t i = 0; i < SCENE_LINES; i++) {
        lines[i] = text[i];
    }
    return lines;
}

// Four scenes, one per refresh, in phase order: the readings on white, an empty
// white screen, the readings on black, an empty black screen. A full loop is
// four refreshes, twelve minutes at this cadence, and the readings are on the
// glass for half of it.
//
// The two scenes carrying text are what tells a redraw apart from a stall.
// Nothing else on the panel does: the numbers move slowly, so a screen left
// over from twenty minutes ago still reads as a plausible one, while a
// background that turned over cannot be misread from across the room.
//
// The two empty scenes are what tells a complete redraw from a partial one. A
// screen full of text hides the residue of the screen before it; a field of
// plain white or plain black shows any ghost of the text that was there.
static void updateDisplay(uint32_t cycle) {
    // The display driver enforces the refresh interval itself and would simply
    // decline; asking first only avoids composing a scene fifteen cycles out of
    // sixteen for nothing.
    if (!epaperPresent() || epaperMsUntilRefreshAllowed() != 0) {
        return;
    }

    // The phase advances only when the panel actually took the image, so a
    // declined or failed refresh does not cost the sequence a step and leave
    // two consecutive refreshes looking alike.
    static uint8_t phase = 0;
    const bool black = phase >= 2;         // phases 2 and 3 run inverted
    const bool blank = (phase % 2) != 0;   // phases 1 and 3 carry no text

    const bool shown = blank ? epaperShowBlank(black)
                             : epaperShowLines(composeScene(cycle),
                                               SCENE_LINES, black);
    if (shown) {
        phase = (phase + 1) % 4;
    }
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

    Serial.println("Weather station receiver starting");
    Serial.printf("Receive experiment: %lu ms window per cycle, %lu ms asleep\n",
                  (unsigned long)RX_WINDOW_MS, (unsigned long)SLEEP_MS);

    // Reported rather than done here: senseChipsPowerOff() already ran at the
    // top of setup(), long before this serial port was usable.
    senseChipsReport();

    // Configure the ADC for rail readings, calibrate it, and print the boot
    // summary (reset reason, rail voltage, die temperature, USB).
    telemetryBegin();

    // Wake the on-board flash and identify it once, printing what it found. A
    // missing chip is reported and then skipped, never waited on.
    flashBegin();

    // Reset the radio, load its 433 MHz configuration and leave it asleep.
    // Done once: the configuration survives the CC1101's own SLEEP state, so a
    // cycle only has to wake the chip, not set it up again. A missing or
    // unwired module is reported and then skipped, never waited on.
    //
    // Before the panel, and not only by habit: this leaves the radio's CSN
    // parked high, and the radio has to be deselected before the panel starts
    // driving the clock and data lines they share.
    cc1101Begin();

    // Reset the panel, prove it answers, and put it back to sleep. It draws
    // nothing measurable between refreshes and keeps whatever image it was
    // last given, so there is nothing to draw here.
    epaperBegin();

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

    // Arm the receiver for 100 ms, read out whatever arrived, and put the radio
    // back into its ~0.2 uA power-down state for the rest of the cycle. It
    // returns there on every path, including the failure ones. Two green blinks
    // report a packet actually caught; a cycle that stays solid green heard
    // only noise, which is the expected outcome of most windows.
    Cc1101Rx rx;
    if (cc1101ReceiveWindow(cycle, RX_WINDOW_MS, &rx)) {
        recordWindow(cycle, rx);
        if (rx.packet) {
            blinkTwice(false, true, false);
        }
    }

    delay(AWAKE_MS);

    // Blink the rail voltage out on the LED. Debug builds only: an LED costs
    // roughly a milliamp while lit, two orders of magnitude above the idle
    // budget, so it is not something a battery build should spend current on.
#if CFG_DEBUG
    telemetryVisualizeLed();
#endif

    // Redraw the panel if 180 s have passed since the last refresh; otherwise
    // this returns having touched nothing. The interval is the panel's, not
    // this experiment's, and it is enforced inside the display module.
    updateDisplay(cycle);

    setLed(false, false, false);
    flashSleep();
    Serial.printf("cycle %lu: LED off, flash in deep power-down, sleeping %lu ms",
                  (unsigned long)cycle, (unsigned long)SLEEP_MS);
    if (epaperPresent()) {
        Serial.printf(" (panel refresh in %lu s)",
                      (unsigned long)(epaperMsUntilRefreshAllowed() / 1000));
    }
    Serial.println();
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

// How often this should expect to catch anything: the transmitter experiment
// sends one packet per ~11.5 s cycle, the two boards run from their own clocks
// with nothing synchronising them, and this window is open for 100 ms of every
// ~13 s. That is a capture probability under 1 % per window — a packet roughly
// every two hours. The window still proves the receiver arms and reports a real
// noise floor every cycle, which is what it is for; catching a packet needs
// either a transmitter sending repeatedly or a much wider window, and that is a
// decision for after the first run.
//
// Measuring the saving: while the USB cable is plugged in you will NOT see
// low-power numbers. The USB peripheral stays powered and the host sends a
// start-of-frame packet every millisecond, each of which briefly wakes the CPU;
// that alone costs a few mA and dwarfs everything else. Run the board from
// battery to measure the sleep current.
//
// The Sense board's IMU and microphone are switched off in setup(); see
// senseChipsPowerOff() in sense.cpp. How much that is worth is still unmeasured,
// and it cannot be predicted from a datasheet: the saving is not the difference
// between "powered" and "powered down", it is the difference between grounded
// and the undefined floating-rail state an unconfigured pin leaves behind, which
// only a meter can settle. sense.cpp carries the step-by-step A/B procedure for
// measuring it, along with the one unverified schematic detail that could make
// the result come out backwards.
//
// One further step is still deliberately left out: enabling the nRF52840's
// internal DC/DC regulator (NRF_POWER->DCDCEN = 1), but only after confirming
// against the XIAO schematic that the required DCC/DEC4 inductors are populated
// — setting it without them makes the supply unstable. It mostly helps the
// active current, not sleep.
//
// The telemetry printed each cycle costs nothing worth counting against that
// budget; see the note at the end of telemetry.cpp.
