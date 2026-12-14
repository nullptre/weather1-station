#include <Arduino.h>
#include <Adafruit_TinyUSB.h>
#include <stdarg.h>

#include "telemetry.h"  // on-board voltage / temperature / reset-reason readings
#include "cc1101.h"     // 433 MHz radio: one receive window per cycle, then SLEEP
#include "clock.h"      // the tick count the window's end is given in
#include "epaper.h"     // Waveshare 4.2-inch panel: the receiver's whole UI
#include "font.h"       // the text and reading fonts the scene is drawn in
#include "flash.h"      // on-board QSPI flash: deep power-down across the sleep
#include "sense.h"      // Sense-only IMU + microphone, held off at their rails
#include "interval.h"   // the cycle interval, which the panel quotes
#include "units.h"      // the transmitters, whose intervals the window is sized to
#include "packet.h"     // the codec the transmitters encode with

// --- Receiver experiment: listen, report, sleep -------------------------------
//
// One cycle = a green flash, a receive window on 433.92 MHz that stays open for
// up to 25 s and closes on the first packet, a line of diagnostics over USB,
// then 10 s asleep. Every sixth cycle or so the e-paper panel is refreshed as
// well, which is as often as its 180 s minimum interval allows. The panel
// alternates between two scenes, the same numbers on white and on black;
// updateDisplay() has the sequence and what it is for.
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
//   sequence leaves the panel blank and reports no error at all, so a white
//   screen proves little by itself. The inverted scene is mostly black, and
//   that is the one a broken sequence cannot fake.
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

// Held to the transmitters' intervals, so that a change of CYCLE_INTERVAL_S or
// of the unit table stops this build instead of silently costing packets: the
// sleep against the fastest unit, row 0, and the window against the slowest,
// the last row.
static_assert(SLEEP_MS < unitIntervalS(0) * 1000,
              "the sleep after a packet must end before the next packet: "
              "choose SLEEP_MS and RX_WINDOW_MS again for these intervals");
static_assert(SLEEP_MS + RX_WINDOW_MS > unitIntervalS(UNIT_COUNT - 1) * 1000,
              "the window after the sleep must reach past the next packet: "
              "choose SLEEP_MS and RX_WINDOW_MS again for these intervals");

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
    // Its radio figures are kept with it, so every line the panel shows about
    // it describes the same packet.
    bool     have_reading;
    Packet   reading;
    uint32_t reading_cycle;  // cycle it arrived in
    uint8_t  reading_len;    // payload bytes
    int16_t  reading_rssi;
    uint8_t  reading_lqi;
} stats;

// Hundredths as a decimal, sign included: -5 reads -0.05, as the transmitter's
// log prints it (printHundredths() in tx/main.cpp).
static void formatHundredths(char *buf, size_t cap, int16_t value) {
    const int32_t magnitude = value < 0 ? -(int32_t)value : value;
    snprintf(buf, cap, "%s%ld.%02ld", value < 0 ? "-" : "",
             (long)(magnitude / 100), (long)(magnitude % 100));
}

// Hundredths rounded to tenths, half away from zero, for the panel: 2485 reads
// 24.9 and -5 reads -0.1. The sign goes only on a value that is not zero once
// rounded, so -4 reads 0.0.
static void formatTenths(char *buf, size_t cap, int16_t value) {
    const int32_t magnitude = value < 0 ? -(int32_t)value : value;
    const int32_t tenths    = (magnitude + 5) / 10;
    snprintf(buf, cap, "%s%ld.%ld", value < 0 && tenths != 0 ? "-" : "",
             (long)(tenths / 10), (long)(tenths % 10));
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
// reads "no SHT45" in the log and --.- on the panel, so a value the mask
// leaves out is never shown.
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
    printReading(cycle, packet);
}

// --- The scene ----------------------------------------------------------------
//
// The transmitter's last reading on top, where the eye lands first, with its
// temperature and humidity drawn large; the receiver's own diagnostics below a
// rule. Every line but the reading row is in the text font, 42 columns across,
// and composed to fit rather than trimmed to fit. The width is spent on
// separating the fields inside a line rather than on longer text: a reading is
// easier to find by its own column than by reading along the row.
//
// Text characters advance by exactly the cell width, because the cell was cut
// to the ink: a handful of glyphs (# % W Y w and the underscore) reach one edge
// or the other, so this is as close as they go without clipping.
//
// The rows get leading instead, because they can afford it. The cell is 16 rows
// only so that the underscore and the bar have somewhere to sit; the letters
// and digits occupy rows 1..14, so 6 px of nominal leading leaves 8 px of clear
// space between one line's ink and the next.
//
// That gives 42 columns across 400 px, with 11 px left over each side.
static const uint16_t MARGIN_X = 11;
static const uint16_t LEADING  = 6;  // under each line's 16 px cell

// The top edge of each part of the scene. The reading row's cell is all ink
// height and has 20 px of clear space above it and 18 px below, and the rule
// 13 px above and 10 px below; the last line's cell ends at y = 280.
static const uint16_t TX_HEADING_Y = 6;
static const uint16_t READING_Y    = 41;
static const uint16_t TX_LINES_Y   = 96;
static const uint16_t RULE_Y       = 143;
static const uint16_t RX_LINES_Y   = 154;

// The reading row. Each value is right-aligned in a five-character field, and
// every value has one decimal, so the point is always the second character
// from the right and holds still as the value changes. A space is not in the
// font and advances a digit's width, so the field is four digit cells and the
// point's advance. Each unit follows its field 4 px later, in the same font on
// the same baseline. The temperature starts at the left margin and at its
// widest ends at x = 207; the humidity is placed so that its unit ends at the
// right margin.
static const uint8_t  VALUE_CHARS = 5;
static const uint16_t VALUE_WIDTH =
    (VALUE_CHARS - 1) * READING_WIDTH + READING_POINT_ADVANCE;
static const uint16_t UNIT_GAP    = 4;
static const uint16_t HUMIDITY_X  =
    EPAPER_WIDTH - MARGIN_X - READING_WIDTH - UNIT_GAP - VALUE_WIDTH;

// One line of text at the left margin, formatted into its 42 columns.
static void drawTextLine(uint16_t y, const char *format, ...)
    __attribute__((format(printf, 2, 3)));

static void drawTextLine(uint16_t y, const char *format, ...) {
    char line[43];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    epaperDrawText(MARGIN_X, y, line, FONT_TEXT);
}

// A value right-aligned in its field, then its unit.
static void drawReading(uint16_t x, const char *value, const char *unit) {
    char field[8];
    snprintf(field, sizeof(field), "%*s", VALUE_CHARS, value);
    const uint16_t end = epaperDrawText(x, READING_Y, field, FONT_READING);
    epaperDrawText(end + UNIT_GAP, READING_Y, unit, FONT_READING);
}

static void drawScene(uint32_t cycle) {
    const uint16_t pitch = FONT_TEXT.height + LEADING;
    static const char DEGREES_C[] = {FONT_DEGREE_SIGN, 'C', '\0'};

    epaperClear();

    // The transmitter's last reading. Both values read --.- until a packet
    // carries them.
    char t[8] = "--.-";
    char h[8] = "--.-";
    uint16_t y = TX_LINES_Y;
    if (stats.have_reading) {
        const Packet &r = stats.reading;
        drawTextLine(TX_HEADING_Y, "TX unit %-4u packet %-6lu reset %s",
                     r.unit_id, (unsigned long)r.sequence, resetName(r.reset_reason));
        if (hasSht45(r)) {
            formatTenths(t, sizeof(t), r.temperature);
            formatTenths(h, sizeof(h), r.humidity);
        }

        // Column 21 keeps the cycle number on the line at six digits.
        char pack[16];
        if (r.mask & PACKET_HAS_PACK_VOLTAGE) {
            snprintf(pack, sizeof(pack), "pack %u mV", r.pack_mv);
        } else {
            snprintf(pack, sizeof(pack), "no pack");
        }
        drawTextLine(y, "%-21sheard in cycle %lu", pack,
                     (unsigned long)stats.reading_cycle);
        y += pitch;

        drawTextLine(y, " %u B    RSSI %d dBm    LQI %u",
                     stats.reading_len, stats.reading_rssi, stats.reading_lqi);
    } else {
        drawTextLine(TX_HEADING_Y, "TX no reading yet");
        drawTextLine(y, "listening up to %lu s or until a packet,",
                     (unsigned long)(RX_WINDOW_MS / 1000));
        y += pitch;
        drawTextLine(y, "asleep %lu s; heard every %lu s once found",
                     (unsigned long)(SLEEP_MS / 1000),
                     (unsigned long)CYCLE_INTERVAL_S);
    }
    drawReading(MARGIN_X, t, DEGREES_C);
    drawReading(HUMIDITY_X, h, "%");

    epaperFillRect(MARGIN_X, RULE_Y, EPAPER_WIDTH - 2 * MARGIN_X, 2);

    // The receiver.
    const uint16_t mv     = readVddMillivolts();
    const int16_t  deci_c = (int16_t)(readDieTemperatureC() * 10.0f);
    const uint32_t up_s   = millis() / 1000;

    y = RX_LINES_Y;
    drawTextLine(y, "RX EXPERIMENT                cycle %lu", (unsigned long)cycle);
    y += pitch;
    // Each counter is padded to six digits, so the columns hold still as the
    // counts grow, and the line still fits when all three reach six digits.
    drawTextLine(y, "windows %-6lu heard %-6lu CRC bad %lu",
                 (unsigned long)stats.windows, (unsigned long)stats.heard,
                 (unsigned long)stats.crc_failures);
    y += pitch;
    if (stats.have_noise) {
        drawTextLine(y, "noise floor %d dBm", stats.noise_dbm);
    } else {
        drawTextLine(y, "noise floor not read yet");
    }
    y += pitch;
    drawTextLine(y, "rail %u.%03u V          die %d.%u %s",
                 mv / 1000, mv % 1000, deci_c / 10,
                 (unsigned)(deci_c < 0 ? -deci_c : deci_c) % 10, DEGREES_C);
    y += pitch;
    drawTextLine(y, "vdd min %u       max %u mV",
                 vddMinMillivolts(), vddMaxMillivolts());
    y += pitch;
    char up[24];
    snprintf(up, sizeof(up), "up %lu h %lu m %lu s",
             (unsigned long)(up_s / 3600), (unsigned long)((up_s / 60) % 60),
             (unsigned long)(up_s % 60));
    drawTextLine(y, "%-28sUSB %s", up, usbPowered() ? "connected" : "absent");
}

// Two scenes, one per refresh, alternating: the readings on white, then the
// same readings on black.
//
// The alternation is what tells a redraw apart from a stall. Nothing else on
// the panel does: the numbers move slowly, so a screen left over from twenty
// minutes ago still reads as a plausible one, while a background that turned
// over cannot be misread from across the room.
static void updateDisplay(uint32_t cycle) {
    // The display driver enforces the refresh interval itself and would simply
    // decline; asking first only avoids drawing a scene fifteen cycles out of
    // sixteen for nothing.
    if (!epaperPresent() || epaperMsUntilRefreshAllowed() != 0) {
        return;
    }

    // The scene flips only when the panel actually took the image, so a
    // declined or failed refresh does not leave two consecutive refreshes
    // looking alike.
    static bool inverted = false;
    drawScene(cycle);
    if (epaperShow(inverted)) {
        inverted = !inverted;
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
    const Ticks until = clockNow() + RX_WINDOW_MS * TICKS_PER_SECOND / 1000;
    if (cc1101ReceiveWindow(until, &rx)) {
        cc1101PrintRx(cycle, rx);
        recordWindow(cycle, rx);
    } else {
        Serial.printf("cycle %lu: no receive window: %s\n", (unsigned long)cycle,
                      cc1101Present() ? "CC1101 did not wake (SO stayed high)"
                                      : "no radio");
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
// transmitters' intervals: a unit arrives every 30-32 s on the bench, the cycle
// interval plus its unit ID (units.h). After a packet at t = 0 the receiver
// sleeps 10 s, flashes for 0.3 s and listens from about 10.3 s to 35.3 s, so
// the next packet, at 30-32 s, falls inside the window and closes it; a panel
// refresh moves the next window about 2 s later, which the gap absorbs. Once
// locked on, every packet is heard, and `heard` keeps pace with `windows` on
// the panel. Before the first packet, and again after a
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
