#include <Arduino.h>
#include <Adafruit_TinyUSB.h>

#include "cc1101.h"
#include "clock.h"
#include "convert.h"
#include "cycle.h"
#include "flash.h"
#include "pack.h"
#include "schedule.h"
#include "sense.h"
#include "sht45.h"
#include "telemetry.h"
#include "unit_config.h"

// The production transmitter: boot once, then one cycle per interval for as
// long as the cells last. What it must do is the `tx-cycle` capability in
// OpenSpec; why: _spec/hardware-architecture.md §19, "The Cycle in Firmware".

// convert.h defines the RESETREAS bits itself so the host tests can use them.
// These keep them equal to the nRF headers'.
static_assert(CONVERT_RESETREAS_RESETPIN == POWER_RESETREAS_RESETPIN_Msk,
              "convert.h's reset-pin bit must match the nRF headers");
static_assert(CONVERT_RESETREAS_DOG == POWER_RESETREAS_DOG_Msk,
              "convert.h's watchdog bit must match the nRF headers");
static_assert(CONVERT_RESETREAS_SREQ == POWER_RESETREAS_SREQ_Msk,
              "convert.h's software-request bit must match the nRF headers");
static_assert(CONVERT_RESETREAS_LOCKUP == POWER_RESETREAS_LOCKUP_Msk,
              "convert.h's lockup bit must match the nRF headers");

// Long enough for a serial monitor to attach after a reset, so the boot log is
// not lost.
static const uint32_t SERIAL_WAIT_MS = 5000;

// The boot indication's timings. Why the LED lights only at boot:
// _spec/hardware-architecture.md §19, "The Cycle in Firmware".
static const uint32_t BOOT_GREEN_MS  = 300;
static const uint32_t BOOT_PAUSE_MS  = 500;
static const uint32_t BOOT_BLUE_MS   = 300;
static const uint32_t BOOT_RED_MS    = 150;  // each flash and the gap after it
static const uint8_t  BOOT_RED_COUNT = 6;

// Active LOW. digitalWrite() rather than analogWrite(), which would leave the
// PWM peripheral running
// (_spec/lessons-learned/power-budget-and-onboard-telemetry.md §2).
static void ledFlash(uint32_t pin, uint32_t ms) {
    digitalWrite(pin, LOW);
    delay(ms);
    digitalWrite(pin, HIGH);
}

// Green once every part is up, then the pack's verdict: blue, or six short red
// flashes. The pack is read here rather than taken from packBegin(), so the
// divider has had the green flash and the pause to settle on a freshly
// connected pack (_spec/transmitter-wiring.md, "Pack Voltage Sense").
static void bootIndication() {
    ledFlash(LED_GREEN, BOOT_GREEN_MS);
    delay(BOOT_PAUSE_MS);

    const uint16_t pack_mv = packReadMillivolts();
    const bool     low     = pack_mv < PACK_LOW_BELOW_MV;
    Serial.printf("Boot indication: pack %u mV, %s\n", pack_mv,
                  low ? "low -> red" : "good -> blue");

    if (!low) {
        ledFlash(LED_BLUE, BOOT_BLUE_MS);
        return;
    }
    for (uint8_t i = 0; i < BOOT_RED_COUNT; i++) {
        ledFlash(LED_RED, BOOT_RED_MS);
        delay(BOOT_RED_MS);
    }
}

void setup() {
    // The IMU and microphone rails float until this runs (sense.h), so it goes
    // first.
    senseChipsPowerOff();

    // The LED stays dark until the boot indication at the end of setup(). Its
    // three channels are active LOW, and initVariant() has already made them
    // outputs.
    digitalWrite(LED_RED, HIGH);
    digitalWrite(LED_GREEN, HIGH);
    digitalWrite(LED_BLUE, HIGH);

    // Wait for a serial monitor only where one can attach. On the pack there is
    // no USB host, and the wait would only hold back the first packet.
    while (usbPowered() && !Serial && millis() < SERIAL_WAIT_MS) {
        delay(10);
    }

    Serial.println("Weather station transmitter starting");
    senseChipsReport();

    telemetryBegin();  // sets up the ADC; prints the reset reason the core latched
    packBegin();

    flashBegin();
    flashSleep();
    Serial.println("QSPI flash: in deep power-down until the next boot");

    const Unit    &unit       = UNITS[UNIT_ID];
    const uint32_t interval_s = unitIntervalS(UNIT_ID);

    cc1101Begin(unit.patable0);
    sht45Begin();

    const uint8_t reset_reason = convertResetReason(readResetReason());
    cycleBegin(reset_reason);
    bootIndication();
    Serial.printf("Unit %u (%s), every %lu s, reset reason %u in its packets, sent "
                  "%lu ticks after each deadline; watchdog started, first packet now\n",
                  UNIT_ID, unit.name, (unsigned long)interval_s, reset_reason,
                  (unsigned long)SCHEDULE_TRANSMIT_OFFSET);

    watchdogStart(interval_s);
    scheduleStart(interval_s);
}

// Hundredths as a decimal, sign included: -5 prints as -0.05.
static void printHundredths(int16_t value) {
    const int32_t magnitude = value < 0 ? -(int32_t)value : value;
    Serial.printf("%s%ld.%02ld", value < 0 ? "-" : "", (long)(magnitude / 100),
                  (long)(magnitude % 100));
}

// One line per cycle, printed after the packet is out. Ticks are 1/1024 s;
// consecutive "sent at" figures differ by exactly one interval.
static void printReport(const CycleReport &report) {
    const Packet &packet = report.packet;
    Serial.printf("packet %lu: ", (unsigned long)packet.sequence);

    if (!report.sensor_measured) {
        Serial.print("no SHT45");
    } else if (packet.mask & PACKET_HAS_TEMPERATURE) {
        printHundredths(packet.temperature);
        Serial.print(" C, ");
        printHundredths(packet.humidity);
        Serial.print(" %RH");
    } else {
        Serial.printf("SHT45 %s", sht45ResultText(report.sensor));
    }
    if (report.sensor_attempts > 1) {
        Serial.printf(" (attempt %u)", report.sensor_attempts);
    }

    Serial.printf(", pack %u mV%s", report.pack_mv,
                  packet.mask & PACKET_HAS_PACK_VOLTAGE ? "" : " (left out)");

    Serial.printf("; measured in %lu ticks, %ssent at tick %lu (deadline +%lu); %s;",
                  (unsigned long)report.measure_ticks,
                  report.overrun ? "OVERRUN, " : "",
                  (unsigned long)report.sent_at,
                  (unsigned long)(report.sent_at - report.deadline),
                  cc1101SendResultText(report.radio));

    uint8_t buf[PACKET_MAX_LEN];
    const size_t len = packetEncode(&packet, buf, sizeof(buf));
    for (size_t i = 0; i < len; i++) {
        Serial.printf(" %02X", buf[i]);
    }
    Serial.println();
}

void loop() {
    printReport(cycleRun());
}
