#include <Arduino.h>
#include <Adafruit_TinyUSB.h>

#include "telemetry.h"  // on-board voltage / temperature / reset-reason readings
#include "cc1101.h"     // 433 MHz radio: one receive window per cycle, then SLEEP
#include "epaper.h"     // Waveshare 4.2-inch panel: the receiver's whole UI
#include "flash.h"      // on-board QSPI flash: deep power-down across the sleep
#include "sense.h"      // Sense-only IMU + microphone, held off at their rails
#include "interval.h"   // the transmitters' interval, which the window is sized to
#include "packet.h"     // the codec the transmitters encode with

// --- Receiver experiment: listen, report, sleep -------------------------------
//
// One cycle = a green flash, a receive window on 433.92 MHz that stays open for
// up to 25 s and closes on the first packet, a line of diagnostics over USB,
// then 10 s asleep. Every sixth cycle or so the e-paper panel is refreshed as
// well, which is as often as its 180 s minimum interval allows. The panel
// works through four scenes, two carrying the same numbers and two
// deliberately empty; updateDisplay() has the sequence and what each scene is
// for.
//
// What each part of a cycle is here to prove:
//
//   The radio arms, hears, and gets back to SLEEP, and the link works end to
//   end: a packet that passes the radio's CRC check decodes with the codec
//   that built it, the log gets one decoded line per packet, and the panel
//   shows the last one. A window that closes empty still reports the
//   channel's noise floor, which is the reading that says the receiver is
//   genuinely listening rather than merely not crashing. With a transmitter
//   on its interval, every packet is heard — see the note on when packets are
//   heard at the end of this file.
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
static const uint32_t GREEN_FLASH_MS = 300;    // LED green, at the start of a cycle
static const uint32_t RX_WINDOW_MS   = 25000;  // radio listening, until the first packet
static const uint32_t SLEEP_MS       = 10000;  // asleep, LED off

// Held to the transmitters' interval, so that a change of CYCLE_INTERVAL_S
// stops this build instead of silently costing packets.
static_assert(SLEEP_MS < CYCLE_INTERVAL_S * 1000,
              "the sleep after a packet must end before the next packet: "
              "choose SLEEP_MS and RX_WINDOW_MS again for this CYCLE_INTERVAL_S");
static_assert(SLEEP_MS + RX_WINDOW_MS > CYCLE_INTERVAL_S * 1000,
              "the window after the sleep must reach past the next packet: "
              "choose SLEEP_MS and RX_WINDOW_MS again for this CYCLE_INTERVAL_S");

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

// --- What the panel gets to say -----------------------------------------------
//
// Everything since boot, kept here rather than in the radio driver: the driver
// reports one window and forgets it, and which of those windows are worth
// remembering is this experiment's business, not the radio's.
static struct {
    uint32_t windows;       // receive windows opened
    uint32_t heard;         // windows that produced a packet
    uint32_t crc_failures;  // of those, how many failed the CRC check
    bool     have_noise;
    int16_t  noise_dbm;

    // The last reading: the last packet that passed the CRC check and decoded.
    // Its radio figures and bytes are kept with it, so every line the panel
    // shows about it describes the same packet.
    bool     have_reading;
    Packet   reading;
    uint32_t reading_cycle;                  // cycle it arrived in
    uint8_t  reading_len;                    // payload bytes
    int16_t  reading_rssi;
    uint8_t  reading_lqi;
    uint8_t  reading_bytes[PACKET_MAX_LEN];  // the first PACKET_MAX_LEN of them
} stats;

// Hundredths as a decimal, sign included: -5 reads -0.05, as the transmitter's
// log prints it (printHundredths() in tx/main.cpp).
static void formatHundredths(char *buf, size_t cap, int16_t value) {
    const int32_t magnitude = value < 0 ? -(int32_t)value : value;
    snprintf(buf, cap, "%s%ld.%02ld", value < 0 ? "-" : "",
             (long)(magnitude / 100), (long)(magnitude % 100));
}

// Names for the codes packet.h defines, which stays their only definition.
static const char *resetName(uint8_t reason) {
    switch (reason) {
        case PACKET_RESET_POWER_ON: return "power-on";
        case PACKET_RESET_PIN:      return "pin";
        case PACKET_RESET_WATCHDOG: return "watchdog";
        case PACKET_RESET_SOFTWARE: return "software";
        case PACKET_RESET_LOCKUP:   return "lockup";
        case PACKET_RESET_OTHER:    return "other";
        default:                    return "unknown";
    }
}

// The transmitter sets the two SHT45 bits together. A packet missing either
// reads "no SHT45", so a value the mask leaves out is never shown.
static const uint8_t SHT45_VALUES = PACKET_HAS_TEMPERATURE | PACKET_HAS_HUMIDITY;

static bool hasSht45(const Packet &p) {
    return (p.mask & SHT45_VALUES) == SHT45_VALUES;
}

// One line per decoded packet, after the driver's raw line for the same window,
// so the two can be read against each other.
static void printReading(uint32_t cycle, const Packet &p) {
    Serial.printf("cycle %lu: unit %u, packet %lu, reset %s, ", (unsigned long)cycle,
                  p.unit_id, (unsigned long)p.sequence, resetName(p.reset_reason));
    if (hasSht45(p)) {
        char t[8], h[8];
        formatHundredths(t, sizeof(t), p.temperature);
        formatHundredths(h, sizeof(h), p.humidity);
        Serial.printf("%s C, %s %%RH, ", t, h);
    } else {
        Serial.print("no SHT45, ");
    }
    if (p.mask & PACKET_HAS_PACK_VOLTAGE) {
        Serial.printf("pack %u mV\n", p.pack_mv);
    } else {
        Serial.println("no pack");
    }
}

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

    // Discarded before it is decoded, as radio-packet's "Framing and
    // integrity" requires (_spec/hardware-architecture.md §20).
    if (!rx.crc_ok) {
        stats.crc_failures++;
        Serial.printf("cycle %lu: CRC failed, packet discarded\n", (unsigned long)cycle);
        return;
    }

    Packet packet;
    if (!packetDecode(rx.payload, rx.length, &packet)) {
        Serial.printf("cycle %lu: CRC ok, but the codec rejected the packet; discarded\n",
                      (unsigned long)cycle);
        return;
    }

    stats.have_reading  = true;
    stats.reading       = packet;
    stats.reading_cycle = cycle;
    stats.reading_len   = rx.length;
    stats.reading_rssi  = rx.rssi_dbm;
    stats.reading_lqi   = rx.lqi;
    memcpy(stats.reading_bytes, rx.payload, sizeof(stats.reading_bytes));
    printReading(cycle, packet);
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

    snprintf(text[0], sizeof(text[0]), "RX EXPERIMENT                cycle %lu",
             (unsigned long)cycle);
    // Each counter is padded to six digits, so the columns hold still as the
    // counts grow, and the line still fits when all three reach six digits.
    snprintf(text[1], sizeof(text[1]), "windows %-6lu heard %-6lu CRC bad %lu",
             (unsigned long)stats.windows, (unsigned long)stats.heard,
             (unsigned long)stats.crc_failures);
    if (stats.have_noise) {
        snprintf(text[2], sizeof(text[2]), "noise floor %d dBm", stats.noise_dbm);
    } else {
        snprintf(text[2], sizeof(text[2]), "noise floor not read yet");
    }

    if (stats.have_reading) {
        const Packet &r = stats.reading;
        snprintf(text[3], sizeof(text[3]), "last reading in cycle %lu",
                 (unsigned long)stats.reading_cycle);
        snprintf(text[4], sizeof(text[4]), "unit %-4u packet %-6lu reset %s",
                 r.unit_id, (unsigned long)r.sequence, resetName(r.reset_reason));

        // The pack voltage keeps its column whether or not the SHT45 values
        // are there.
        char sht45[24];
        if (hasSht45(r)) {
            char t[8], h[8];
            formatHundredths(t, sizeof(t), r.temperature);
            formatHundredths(h, sizeof(h), r.humidity);
            snprintf(sht45, sizeof(sht45), "%6s C    %6s %%RH", t, h);
        } else {
            snprintf(sht45, sizeof(sht45), " no SHT45");
        }
        if (r.mask & PACKET_HAS_PACK_VOLTAGE) {
            snprintf(text[5], sizeof(text[5]), "%-22s     pack %u mV", sht45, r.pack_mv);
        } else {
            snprintf(text[5], sizeof(text[5]), "%-22s     no pack", sht45);
        }

        snprintf(text[6], sizeof(text[6]), " %u B    RSSI %d dBm    LQI %u",
                 stats.reading_len, stats.reading_rssi, stats.reading_lqi);

        // The whole packet: PACKET_MAX_LEN bytes at three characters each is
        // exactly the panel's width.
        const uint8_t shown = stats.reading_len < PACKET_MAX_LEN
                                  ? stats.reading_len
                                  : (uint8_t)PACKET_MAX_LEN;
        char *cursor = text[7];
        size_t left  = sizeof(text[7]);
        for (uint8_t i = 0; i < shown; i++) {
            const int written = snprintf(cursor, left, " %02X", stats.reading_bytes[i]);
            if (written < 0 || (size_t)written >= left) {
                break;  // snprintf reports what it wanted, not what it wrote
            }
            cursor += written;
            left   -= written;
        }
    } else {
        snprintf(text[3], sizeof(text[3]), "no reading yet");
        snprintf(text[4], sizeof(text[4]), "listening up to %lu s per cycle, stopping",
                 (unsigned long)(RX_WINDOW_MS / 1000));
        snprintf(text[5], sizeof(text[5]), "on a packet, then asleep for %lu s",
                 (unsigned long)(SLEEP_MS / 1000));
        snprintf(text[6], sizeof(text[6]), "once found, a transmitter sending every");
        snprintf(text[7], sizeof(text[7]), "%lu s is heard every time",
                 (unsigned long)CYCLE_INTERVAL_S);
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
    Serial.printf("Receive experiment: up to %lu ms window per cycle, closed by "
                  "a packet, %lu ms asleep\n",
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

    // One green flash per cycle, a different color from the boot indicator's
    // blue. It is all the LED does in the loop.
    setLed(false, true, false);
    Serial.printf("cycle %lu: awake\n", (unsigned long)cycle);
    delay(GREEN_FLASH_MS);
    setLed(false, false, false);

    flashWake();
    flashVerify(cycle);

    // Listen for up to RX_WINDOW_MS; the driver closes the window as soon as a
    // packet has been read out. It puts the radio back into its ~0.2 uA
    // power-down state for the rest of the cycle, on every path, including the
    // failure ones.
    Cc1101Rx rx;
    if (cc1101ReceiveWindow(cycle, RX_WINDOW_MS, &rx)) {
        recordWindow(cycle, rx);
    }

    // Redraw the panel if 180 s have passed since the last refresh; otherwise
    // this returns having touched nothing. The interval is the panel's, not
    // this experiment's, and it is enforced inside the display module.
    updateDisplay(cycle);

    flashSleep();
    Serial.printf("cycle %lu: flash in deep power-down, sleeping %lu ms",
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

// When packets are heard. The window and the sleep are sized against the
// transmitters' interval, CYCLE_INTERVAL_S, 30 s on the bench. After a packet
// at t = 0 the receiver sleeps 10 s, flashes for 0.3 s and listens from about
// 10.3 s to 35.3 s, so the next packet, at 30 s, falls inside the window and
// closes it; a panel refresh moves the next window about 2 s later, which the
// gap absorbs. Once locked on, every packet is heard, and `heard` keeps pace with
// `windows` on the panel. Before the first packet, and again after a
// transmitter reset moves its schedule, a 25 s window in every ~35 s cycle
// finds the transmitter within two cycles, though not necessarily its packet 0
// (_spec/lessons-learned/experiments-rx-link-1213-bench.md). A lost packet
// costs only itself: the window closes empty at ~35 s, and the next one, from
// ~45.6 s, hears the packet at 60 s. A 10 s window would close at ~20.3 s,
// before the next packet, and lock onto every other one. Predicting each
// arrival and opening a short window instead is the production receiver's job
// (_spec/arrival-tracking.md).
//
// The price is current: the CPU polls GDO0 with the radio in RX for about
// two-thirds of the time once locked on, tens of milliamps, so this is a
// firmware for the bench on USB. The 10 s sleep keeps the idle current
// measurable on battery.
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
