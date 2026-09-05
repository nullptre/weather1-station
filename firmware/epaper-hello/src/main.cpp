#include <Arduino.h>
#include <Adafruit_TinyUSB.h>
#include <SPI.h>

#include "waveshare/epd4in2_V2.h"  // Waveshare's own driver, vendored verbatim
#include "waveshare/epdpaint.h"    // and their own drawing helper and fonts

// --- Hello world on the e-paper, drawn by Waveshare's own SDK -----------------
//
// One question, and only one: does the vendor's unmodified code light this
// panel on this wiring? Everything that could confuse the answer is left out.
// No radio, no flash, no CPU sleep, no rail switching, no power measurement —
// and no driver of ours. The panel's VCC is on the 3.3 V rail directly, the
// P-FET of _spec/receiver-wiring.md is not fitted, and D4 is never touched.
//
// So a failure here has almost nothing left to be. It is the wiring, the
// module, or the 3.3 V rail — not a command sequence we transcribed.
//
// The vendor SDK lives in waveshare/, with its provenance and the single edit
// made to it (the pin numbers) recorded in waveshare/README.md.
//
// Two things this build does NOT relax, because they destroy the panel
// permanently (_spec/hardware-architecture.md section 11):
//
//   Deep sleep after the refresh. That is a panel command, not power saving,
//   and Waveshare's own demo ends with it too.
//
//   180 s between refreshes. This firmware refreshes exactly once per run, so
//   the only way to break the rule is to reset or re-upload twice in quick
//   succession — which is precisely what a bench session does. Hence the wait
//   before the one refresh: millis() restarts at every upload, so counting the
//   180 s from boot is what makes the rule survive one.

#define COLORED     0  // a cleared bit: the panel drives that pixel black
#define UNCOLORED   1  // a set bit: white. Waveshare's naming, kept

// The whole panel in RAM, 400 x 300 at one bit per pixel. An Arduino UNO cannot
// hold this, which is why the vendor demo draws in strips; the nRF52840 has
// 256 KB and can simply keep the frame.
static unsigned char frame[EPD_WIDTH / 8 * EPD_HEIGHT];

static Epd epd;

// _spec/receiver-wiring.md: the CC1101 shares SCK and MOSI with the panel. It
// is deselected by CSN idling high, and nothing else in this build brings the
// radio up, so parking the pin is the whole of what the radio needs here.
// Doing it before SPI.begin() means the bus never runs with CSN floating.
static const uint8_t PIN_CC1101_CSN = D7;

static void drawHelloWorld() {
    Paint paint(frame, EPD_WIDTH, EPD_HEIGHT);
    paint.Clear(UNCOLORED);

    paint.DrawRectangle(4, 4, EPD_WIDTH - 5, EPD_HEIGHT - 5, COLORED);

    paint.DrawStringAt(30,  40, "Hello, world!", &Font24, COLORED);
    paint.DrawHorizontalLine(30, 72, 260, COLORED);

    paint.DrawStringAt(30,  90, "Waveshare 4.2in V2, SSD1683", &Font16, COLORED);
    paint.DrawStringAt(30, 112, "vendor SDK, unmodified", &Font16, COLORED);

    paint.DrawStringAt(30, 150, "BUSY D0  RST D1  CS D3  DC D5", &Font12, COLORED);
    paint.DrawStringAt(30, 166, "SCK D8  MOSI D10  (CC1101 CSN D7 high)", &Font12, COLORED);
    paint.DrawStringAt(30, 182, "VCC on 3V3 directly, no rail switch", &Font12, COLORED);

    // Sharp edges and a curve, black and white both fully driven: if the update
    // ran to completion these are crisp, and if it did not they are the grey
    // smear that says so.
    paint.DrawFilledRectangle(30, 215, 90, 275, COLORED);
    paint.DrawCircle(150, 245, 30, COLORED);
    paint.DrawFilledCircle(240, 245, 30, COLORED);
    paint.DrawStringAt(285, 240, "black on", &Font12, COLORED);
    paint.DrawStringAt(285, 256, "white = ok", &Font12, COLORED);
}

void setup() {
    pinMode(LED_RED,   OUTPUT);
    pinMode(LED_GREEN, OUTPUT);
    pinMode(LED_BLUE,  OUTPUT);
    digitalWrite(LED_RED,   HIGH);   // the LEDs are active LOW
    digitalWrite(LED_GREEN, HIGH);
    digitalWrite(LED_BLUE,  LOW);    // blue while the board waits to refresh

    pinMode(PIN_CC1101_CSN, OUTPUT);
    digitalWrite(PIN_CC1101_CSN, HIGH);

    // IfInit() configures BUSY too, but not until the refresh. An nRF52 pad
    // left at its reset state has its input buffer disconnected and reads 0
    // whatever the panel is doing, so the readings printed before then would
    // otherwise be a fiction.
    pinMode(BUSY_PIN, INPUT);

    while (!Serial && millis() < 5000) {
        delay(10);
    }

    Serial.println("e-paper hello world: Waveshare's own SDK, nothing else");
    Serial.println("panel VCC wired to 3V3 directly; D4 (rail switch) unused");
    Serial.printf("pins: BUSY %u, RST %u, CS %u, DC %u; CC1101 CSN %u parked high\n",
                  BUSY_PIN, RST_PIN, CS_PIN, DC_PIN, PIN_CC1101_CSN);
    Serial.printf("frame buffer %u bytes for %ux%u\n",
                  (unsigned)sizeof(frame), EPD_WIDTH, EPD_HEIGHT);
}

// The panel is destroyed by refreshes closer together than this, and millis()
// restarts at every upload, so the countdown runs from boot.
static const uint32_t MIN_REFRESH_MS = 180UL * 1000UL;

static void halt(const char *why) {
    Serial.printf("halt: %s\n", why);
    Serial.flush();
    while (true) {
        digitalWrite(LED_BLUE, LOW);
        delay(900);
        digitalWrite(LED_BLUE, HIGH);
        delay(100);
    }
}

void loop() {
    if (millis() < MIN_REFRESH_MS) {
        Serial.printf("waiting: refresh allowed in %lu s (BUSY reads %d)\n",
                      (unsigned long)((MIN_REFRESH_MS - millis()) / 1000),
                      digitalRead(BUSY_PIN));
        delay(10000);
        return;
    }

    digitalWrite(LED_BLUE, HIGH);
    digitalWrite(LED_GREEN, LOW);

    // Every line below names its step before taking it, because the vendor's
    // ReadBusy() waits on the panel forever with no timeout — kept that way on
    // purpose. If the console stops, the last line printed is the stage that
    // never got its answer, which is a better finding than an expired timeout.
    Serial.printf("Init(): reset, soft reset, window setup (BUSY %d)\n",
                  digitalRead(BUSY_PIN));
    uint32_t t0 = millis();
    if (epd.Init() != 0) {
        halt("Init() reported a failure");
    }
    Serial.printf("Init(): done in %lu ms (BUSY %d)\n",
                  (unsigned long)(millis() - t0), digitalRead(BUSY_PIN));

    drawHelloWorld();
    Serial.println("frame drawn in RAM");

    Serial.printf("Display(): writing %u B twice, then a full update\n",
                  (unsigned)sizeof(frame));
    t0 = millis();
    epd.Display(frame);
    Serial.printf("Display(): done in %lu ms (BUSY %d)\n",
                  (unsigned long)(millis() - t0), digitalRead(BUSY_PIN));

    epd.Sleep();
    Serial.println("Sleep(): panel in deep sleep");

    digitalWrite(LED_GREEN, HIGH);
    halt("one refresh done — reset the board to run it again, "
         "but leave 180 s between resets");
}
