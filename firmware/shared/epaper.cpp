#include <Arduino.h>
#include <SPI.h>
#include <nrf_gpio.h>

#include "epaper.h"
#include "font.h"

// --- Which controller this is, and why it matters -----------------------------
//
// The module is a Waveshare 4.2-inch e-paper, board revision 2.2
// (_spec/devices.md). Rev 2.1 and earlier carry a UC8176 (IL0398); **Rev 2.2
// carries an SSD1683**, the same controller as Good Display's GDEY042T81 panel,
// and the two command sets are not compatible. Almost every "Waveshare 4.2
// inch" example in circulation is the IL0398 sequence, and feeding it to an
// SSD1683 produces a blank panel and no error of any kind — every write is
// accepted and nothing is ever displayed.
//
// The sequences below were taken from GxEPD2's GxEPD2_420_GDEY042T81 driver
// (src/gdey/, https://github.com/ZinggJM/GxEPD2), read as a reference rather
// than linked as a dependency: five commands and a framebuffer do not need a
// graphics library, and this firmware wants the SPI bus brought up and torn
// down on its own terms (see busEnd() below).
//
// There is no way to read anything back from the panel — MISO is not wired to
// it, only DIN — so BUSY is the single feedback path the controller has. That
// makes BUSY both the way to wait for a refresh and the only possible presence
// check.

// --- Pins ---------------------------------------------------------------------
//
// _spec/receiver-wiring.md is the assignment of record. SCK and MOSI are fixed
// by the board at D8/D10 and shared with the radio; the panel has no MISO.
static const uint8_t PIN_EPD_BUSY = D0;  // P0.02, input, HIGH while busy
static const uint8_t PIN_EPD_RST  = D1;  // P0.03, output, active LOW
static const uint8_t PIN_EPD_CS   = D3;  // P0.29, output, active LOW
static const uint8_t PIN_EPD_DC   = D5;  // P0.05, output, LOW = command

// Both devices on this bus are SPI mode 0 and about 4 MHz suits both
// (_spec/receiver-wiring.md).
static const uint32_t EPD_SPI_HZ = 4000000;

// --- SSD1683 commands ---------------------------------------------------------
static const uint8_t SSD1683_DRIVER_OUTPUT   = 0x01;
static const uint8_t SSD1683_DEEP_SLEEP      = 0x10;
static const uint8_t SSD1683_DATA_ENTRY      = 0x11;
static const uint8_t SSD1683_SW_RESET        = 0x12;
static const uint8_t SSD1683_TEMP_SENSOR     = 0x18;
static const uint8_t SSD1683_ACTIVATE        = 0x20;
static const uint8_t SSD1683_UPDATE_CTRL1    = 0x21;
static const uint8_t SSD1683_UPDATE_CTRL2    = 0x22;
static const uint8_t SSD1683_WRITE_RAM_BW    = 0x24;
static const uint8_t SSD1683_WRITE_RAM_PREV  = 0x26;
static const uint8_t SSD1683_BORDER_WAVEFORM = 0x3C;
static const uint8_t SSD1683_RAM_X_RANGE     = 0x44;
static const uint8_t SSD1683_RAM_Y_RANGE     = 0x45;
static const uint8_t SSD1683_RAM_X_COUNTER   = 0x4E;
static const uint8_t SSD1683_RAM_Y_COUNTER   = 0x4F;

// --- Geometry and layout ------------------------------------------------------
static const uint16_t EPD_WIDTH  = 400;
static const uint16_t EPD_HEIGHT = 300;
static const uint16_t ROW_BYTES  = EPD_WIDTH / 8;  // 50

// The framebuffer. 15 kB of the nRF52840's 256 kB, which buys the ability to
// compose a whole scene before any of it goes to the panel — the alternative,
// generating pixels row by row during the SPI write, would have to be redone
// for the second RAM write below.
//
// It lives in RAM, and that is load-bearing rather than incidental: the SPIM is
// an EasyDMA peripheral and EasyDMA cannot address flash, so a burst from a
// `const` table would silently transfer nothing at all. See
// _spec/lessons-learned/cc1101-over-nrf52840-spi.md section 2.
static uint8_t frame[ROW_BYTES * EPD_HEIGHT];

// Characters advance by exactly the cell width, because the cell was cut to the
// ink: a handful of glyphs (# % W Y w and the underscore) reach one edge or the
// other, so this is as close as they go without clipping.
//
// The rows get leading instead, because they can afford it. The cell is 16 rows
// only so that the underscore and the bar have somewhere to sit; the letters
// and digits occupy rows 1..14, so 6 px of nominal leading leaves 8 px of clear
// space between one line's ink and the next.
//
// That gives 42 columns across 400 px and 13 rows down 300 px, with the margins
// what is left over: 11 px each side, 6 px at the top.
static const uint16_t MARGIN_X  = 11;
static const uint16_t MARGIN_Y  = 6;
static const uint16_t COL_W     = FONT_WIDTH;        // the cell is the advance
static const uint16_t LINE_H    = FONT_HEIGHT + 6;   // 16 px cell + 6 px leading
static const uint8_t  MAX_COLS  = (EPD_WIDTH - 2 * MARGIN_X) / COL_W;    // 42
static const uint8_t  MAX_LINES = (EPD_HEIGHT - MARGIN_Y) / LINE_H;      // 13

// The manufacturer's minimum interval between refreshes. Violating it destroys
// the panel permanently (_spec/hardware-architecture.md section 11), which is
// why it is enforced here and not left to a caller.
static const uint32_t MIN_REFRESH_MS = 180000;

static bool     present         = false;
static uint32_t last_refresh_ms = 0;

// --- Waiting ------------------------------------------------------------------
//
// Every wait the SSD1683 asks for is a hardware timing requirement, and on this
// core delay() cannot carry one: it truncates milliseconds to 1024 Hz ticks,
// deducts however long a USB CDC flush took from the wait, and returns
// immediately if the flush alone was long enough. delay(10) guarantees about
// 8.8 ms with no monitor attached and can be near zero with one
// (_spec/lessons-learned/time-is-counted-in-ticks.md).
//
// delayMicroseconds() is a calibrated busy loop and has none of that. It costs
// full CPU current while it runs, which for the ~50 ms a refresh spends in here
// once every 180 s is nothing next to the 8 mA the panel itself draws.
static void settleMs(uint32_t ms) {
    while (ms--) {
        delayMicroseconds(1000);
    }
}

// BUSY reads HIGH while the controller is working. Both directions are polled
// with a timeout rather than waited out blind: a panel that never answers has
// to be reported, not hung on.
static bool waitBusyHigh(uint32_t timeout_ms) {
    const uint32_t start = millis();
    while (millis() - start <= timeout_ms) {
        if (digitalRead(PIN_EPD_BUSY) == HIGH) {
            return true;
        }
    }
    return false;
}

static bool waitBusyLow(uint32_t timeout_ms) {
    const uint32_t start = millis();
    while (digitalRead(PIN_EPD_BUSY) == HIGH) {
        if (millis() - start > timeout_ms) {
            return false;
        }
        delay(2);  // no timing requirement rests on this; it is only a poll gap
    }
    return true;
}

// --- Bus and idle state -------------------------------------------------------
//
// The SPI peripheral is brought up per use and taken down with SPI.end(), for
// the same reason the radio driver does it: this board's SPI object is SPIM3,
// which keeps drawing current after being disabled unless the anomaly 195
// workaround inside nrfx_spim_uninit() runs, and only SPI.end() reaches it.
// endTransaction() does not (cc1101-over-nrf52840-spi.md section 1).
static void busBegin() {
    SPI.begin();
    SPI.beginTransaction(SPISettings(EPD_SPI_HZ, MSBFIRST, SPI_MODE0));
}

static void busEnd() {
    SPI.endTransaction();
    SPI.end();

    // SPI.end() leaves SCK and MOSI undriven. Both are shared with the radio,
    // so park them at a defined level rather than floating; the next user of
    // the bus starts from a known state either way.
    pinMode(PIN_SPI_SCK, OUTPUT);
    digitalWrite(PIN_SPI_SCK, LOW);
    pinMode(PIN_SPI_MOSI, OUTPUT);
    digitalWrite(PIN_SPI_MOSI, LOW);
}

// The panel sits on the permanent 3.3 V rail, so between refreshes it is parked
// rather than unpowered (_spec/hardware-architecture.md section 11). Two things
// have to hold of that parked state:
//
//   - The panel must not be left driving. panelSleep() has already issued the
//     deep-sleep command; RST held low on top of that is a second guarantee
//     which does not depend on the controller having received anything. A
//     pull-down on the same line extends it to the times firmware is not
//     running at all (_spec/receiver-wiring.md, *The RST Pull-Down*).
//   - The panel must ignore the shared bus. It stays powered while the radio
//     uses SCK and MOSI, so CS is parked HIGH — deselected — and the panel
//     cannot mistake radio traffic for commands.
static void parkPanel() {
    digitalWrite(PIN_EPD_CS, HIGH);
    digitalWrite(PIN_EPD_DC, LOW);
    digitalWrite(PIN_EPD_RST, LOW);

    // BUSY is an input on this side, and an input buffer looking at a floating
    // pin is the one configuration that can draw real current on a microamp
    // budget. Disconnect it.
    nrf_gpio_cfg_default(g_ADigitalPinMap[PIN_EPD_BUSY]);
}

// --- Talking to the controller ------------------------------------------------
//
// DC low marks a command byte, DC high a data byte, and CS frames each access.
// The controller latches on the CS edges, so a command and its data are
// separate assertions.
static void writeCommand(uint8_t cmd) {
    digitalWrite(PIN_EPD_DC, LOW);
    digitalWrite(PIN_EPD_CS, LOW);
    SPI.transfer(cmd);
    digitalWrite(PIN_EPD_CS, HIGH);
    digitalWrite(PIN_EPD_DC, HIGH);
}

static void writeData(uint8_t value) {
    digitalWrite(PIN_EPD_CS, LOW);
    SPI.transfer(value);
    digitalWrite(PIN_EPD_CS, HIGH);
}

// Push the whole framebuffer into one of the controller's two RAM planes. This
// is the one place a burst is worth having, and it is safe: `frame` is in RAM,
// so EasyDMA can reach it.
static void writeFrame(uint8_t ram_command) {
    writeCommand(ram_command);
    digitalWrite(PIN_EPD_CS, LOW);
    SPI.transfer(frame, nullptr, sizeof(frame));
    digitalWrite(PIN_EPD_CS, HIGH);
}

// x is in pixels but the RAM is addressed in bytes, so the window's horizontal
// edges are x/8. The vertical edges are 16-bit, low byte first.
static void setRamWindowFullScreen() {
    writeCommand(SSD1683_DATA_ENTRY);
    writeData(0x03);  // x increases, then y increases: normal raster order

    writeCommand(SSD1683_RAM_X_RANGE);
    writeData(0);
    writeData((EPD_WIDTH - 1) / 8);

    writeCommand(SSD1683_RAM_Y_RANGE);
    writeData(0);
    writeData(0);
    writeData((EPD_HEIGHT - 1) % 256);
    writeData((EPD_HEIGHT - 1) / 256);

    writeCommand(SSD1683_RAM_X_COUNTER);
    writeData(0);

    writeCommand(SSD1683_RAM_Y_COUNTER);
    writeData(0);
    writeData(0);
}

// Release the panel from its parked state, reset the controller and load the
// configuration it loses every time it is put to sleep. Returns false if BUSY
// never answered, which is the only evidence available that a panel is attached
// at all.
//
// A panel coming out of deep sleep needs the hardware reset and the full
// initialisation below, every time — there is no cheaper way back.
static bool bringUp(bool report) {
    pinMode(PIN_EPD_BUSY, INPUT_PULLDOWN);  // an unwired pin then reads LOW, not noise
    pinMode(PIN_EPD_CS, OUTPUT);
    digitalWrite(PIN_EPD_CS, HIGH);
    pinMode(PIN_EPD_DC, OUTPUT);
    digitalWrite(PIN_EPD_DC, HIGH);
    pinMode(PIN_EPD_RST, OUTPUT);
    digitalWrite(PIN_EPD_RST, HIGH);
    settleMs(100);

    digitalWrite(PIN_EPD_RST, LOW);
    settleMs(2);
    digitalWrite(PIN_EPD_RST, HIGH);
    // 100 / 2 / 100 ms, and none of it is padding: at 10 / 10 / 10 every
    // refresh timed out on BUSY and left the panel washed out. A panel
    // addressed before it is ready accepts every byte and reports nothing, so
    // the damage surfaces later as an update that never finishes and never as
    // an error here.
    //
    // BUSY is watched across the settle rather than after it: BUSY rising at
    // all is the only evidence available that a panel is attached, and by the
    // end of 100 ms it has long since fallen.
    const bool busy_after_reset = waitBusyHigh(20);
    waitBusyLow(200);
    settleMs(100);

    busBegin();

    writeCommand(SSD1683_SW_RESET);
    const bool busy_after_swreset = waitBusyHigh(20);
    const bool settled = waitBusyLow(500);

    if (report) {
        Serial.printf("e-paper: BUSY after RST %s, after SWRESET %s, cleared %s\n",
                      busy_after_reset ? "yes" : "no",
                      busy_after_swreset ? "yes" : "no",
                      settled ? "yes" : "no");
    }

    if (!busy_after_reset && !busy_after_swreset) {
        return false;
    }

    writeCommand(SSD1683_UPDATE_CTRL1);
    writeData(0x40);  // bypass the red plane as 0
    writeData(0x00);  // single chip

    // The border follows the update's own waveform, so the frame around the
    // image ends the refresh at the same level as the pixels beside it.
    writeCommand(SSD1683_BORDER_WAVEFORM);
    writeData(0x05);

    writeCommand(SSD1683_DRIVER_OUTPUT);
    writeData((EPD_HEIGHT - 1) % 256);  // 299 = 0x012B, low byte first
    writeData((EPD_HEIGHT - 1) / 256);
    writeData(0x00);  // scan forward, no interlace

    // Selects the controller's built-in temperature sensor. The full-update
    // waveform below loads a temperature from it, which is what makes the
    // refresh timing right across the room's temperature range.
    writeCommand(SSD1683_TEMP_SENSOR);
    writeData(0x80);

    setRamWindowFullScreen();
    return true;
}

// --- The update ---------------------------------------------------------------
//
// One activation for the whole update, which is what both Waveshare's own
// driver and GxEPD2 send. It releases BUSY in about 1.7 s.
//
// Display Update Control 2 can also run the steps separately — enable the
// clock, load the temperature and the waveform, drive the panel, bring the
// analog supply back down — and that does not work here. The drive step alone
// is 0xC4, which sets no disable bits, so when the ink has finished moving the
// clock and the analog supply are still running and the controller is still in
// an update: BUSY never comes down and the wait can only ever expire. Do not
// decompose this to find out where a refresh is spending its time; the answer
// will be an artifact of the decomposition.
//
// _spec/lessons-learned/e-paper-panel-bring-up.md
static const uint8_t UPDATE_FULL_SEQUENCE = 0xF7;

// GxEPD2 quotes 1.2 s for a full refresh on this controller and the vendor SDK
// measured 1.9 s here including both RAM writes. The waveform gets longer as
// the panel gets colder, so the timeout is deliberately generous: it is here to
// stop a dead panel hanging the receiver, not to bound a healthy one.
static const uint32_t UPDATE_TIMEOUT_MS = 20000;

// ACTIVATE returns as soon as the controller has taken the byte; the seconds of
// waveform that follow show only as BUSY staying high. That window is not free
// time for the caller: SCK and MOSI stay claimed until busEnd(), so the radio
// cannot have the bus, and the panel is awake at high voltage until it is put
// to sleep — which is why every path out of a started refresh has to reach
// panelSleep() or abortAndSleep().
static bool runUpdate() {
    writeCommand(SSD1683_UPDATE_CTRL2);
    writeData(UPDATE_FULL_SEQUENCE);
    writeCommand(SSD1683_ACTIVATE);

    const uint32_t started = millis();
    if (!waitBusyLow(UPDATE_TIMEOUT_MS)) {
        return false;
    }
    Serial.printf("e-paper: update took %lu ms\n",
                  (unsigned long)(millis() - started));
    return true;
}

// The rule that destroys panels: this must run at the end of every refresh,
// without exception. Leaving the panel awake holds it at high voltage and
// damages the diaphragm permanently
// (_spec/hardware-architecture.md section 11).
static void panelSleep() {
    writeCommand(SSD1683_DEEP_SLEEP);
    writeData(0x01);
}

// The way out of a stalled update. A controller that believes it is mid-update
// keeps the analog supply on and will not take another activation, so the panel
// stays at the high voltage section 11 destroys it with for as long as the
// firmware waits. RST is the one line that stops it regardless: pulling it low
// drops the drive immediately, and the controller can then be reset and put to
// sleep the ordinary way.
static void abortAndSleep() {
    digitalWrite(PIN_EPD_RST, LOW);
    settleMs(10);
    digitalWrite(PIN_EPD_RST, HIGH);
    waitBusyLow(200);
    settleMs(10);

    writeCommand(SSD1683_SW_RESET);
    waitBusyLow(500);
    panelSleep();
}

// --- Drawing ------------------------------------------------------------------
//
// A set bit is white and a clear bit is black, which is why the buffer starts
// as 0xFF and drawing clears bits. The leftmost pixel of a byte is bit 7.
static void clearFrame() {
    memset(frame, 0xFF, sizeof(frame));
}

// Turn the finished scene over: background black, ink white. Done as a last
// pass across the whole buffer rather than by teaching each drawing routine
// which way round it is working — the glyphs, the rule and the empty margins
// all flip together, and nothing above this line has to know.
static void invertFrame() {
    for (size_t i = 0; i < sizeof(frame); i++) {
        frame[i] = (uint8_t)~frame[i];
    }
}

static void drawBlackPixel(uint16_t x, uint16_t y) {
    if (x >= EPD_WIDTH || y >= EPD_HEIGHT) {
        return;
    }
    frame[y * ROW_BYTES + (x >> 3)] &= (uint8_t)~(0x80 >> (x & 7));
}

static void drawBlackRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
    for (uint16_t dy = 0; dy < h; dy++) {
        for (uint16_t dx = 0; dx < w; dx++) {
            drawBlackPixel(x + dx, y + dy);
        }
    }
}

// One panel pixel per font pixel. Magnifying a smaller font to the same size
// instead — a 5x8 glyph drawn in 2x2 blocks, say — costs the same RAM and the
// same time and looks worse at every stroke: the glyph still has only 40 pixels
// of shape, so each stem is a bar two pixels thick and each diagonal a staircase
// of squares. The panel has 400x300 real pixels and the only way to spend them
// on legibility is a font with that much detail to give — and a font drawn at
// its own size costs fewer of them per character than one blown up to match.
//
// The whole cell is walked, including the rows and columns that are blank in
// most glyphs. The outer columns are the side bearings that keep neighbouring
// characters apart, and the last rows carry the descenders of g, j, p, q and y
// and the tails of the comma and semicolon — stopping at the lowest row a
// capital letter sets turns a 'y' into something very close to a 'v'.
static void drawChar(uint16_t x, uint16_t y, char c) {
    if (c < FONT_FIRST || c > FONT_LAST) {
        c = '?';
    }
    const uint8_t *glyph =
        &FONT_DEJAVU_9X16[(uint8_t)(c - FONT_FIRST) * FONT_ROW_BYTES * FONT_HEIGHT];
    for (uint8_t row = 0; row < FONT_HEIGHT; row++) {
        const uint8_t *bits = &glyph[row * FONT_ROW_BYTES];
        for (uint8_t col = 0; col < FONT_WIDTH; col++) {
            if (bits[col >> 3] & (uint8_t)(0x80 >> (col & 7))) {
                drawBlackPixel(x + col, y + row);
            }
        }
    }
}

static void drawLine(uint8_t index, const char *text) {
    const uint16_t y = MARGIN_Y + index * LINE_H;
    for (uint8_t col = 0; col < MAX_COLS && text[col] != '\0'; col++) {
        drawChar(MARGIN_X + col * COL_W, y, text[col]);
    }
}

// --- Public interface ---------------------------------------------------------

bool epaperPresent() {
    return present;
}

uint32_t epaperMsUntilRefreshAllowed() {
    // last_refresh_ms starts at zero, so this also counts from boot — which is
    // what makes the 180 s rule survive a reset. Firmware uploads reset the
    // board without power-cycling the panel, and millis() starts over each
    // time, so a refresh during the first 180 s of a run could otherwise land
    // seconds after the one before the reset.
    const uint32_t since = millis() - last_refresh_ms;
    return since >= MIN_REFRESH_MS ? 0 : MIN_REFRESH_MS - since;
}

bool epaperBegin() {
    present = false;

    // Deliberately no refresh here. The panel keeps its last image with no
    // power at all, so there is nothing to restore at boot, and a clearing
    // refresh at boot is exactly the refresh that could land within 180 s of
    // the previous run's last one.
    const bool answered = bringUp(true);
    panelSleep();
    busEnd();
    parkPanel();

    if (!answered) {
        Serial.println("e-paper: not detected (BUSY never asserted) — display "
                       "steps will be skipped");
        return false;
    }

    present = true;
    Serial.println("e-paper: BUSY D0, RST D1, CS D3, DC D5");
    Serial.printf("e-paper: SSD1683 %ux%u answered, asleep and parked; "
                  "first refresh in %lu s\n",
                  EPD_WIDTH, EPD_HEIGHT,
                  (unsigned long)(epaperMsUntilRefreshAllowed() / 1000));
    return true;
}

// One refresh: wake the panel, initialise, fill both RAM planes, run the update,
// sleep the panel and park it again.
static bool refresh(const char *const *lines, uint8_t count, bool inverted) {
    if (!present || epaperMsUntilRefreshAllowed() != 0) {
        return false;
    }

    clearFrame();
    if (count > MAX_LINES) {
        count = MAX_LINES;
    }
    for (uint8_t i = 0; i < count; i++) {
        drawLine(i, lines[i]);
    }
    if (count > 1) {
        // A rule under the heading, centred in the leading between the first
        // cell and the second so it touches neither, descenders included.
        drawBlackRect(MARGIN_X, MARGIN_Y + FONT_HEIGHT + 2,
                      EPD_WIDTH - 2 * MARGIN_X, 2);
    }
    if (inverted) {
        invertFrame();
    }

    const uint32_t start = millis();
    if (!bringUp(false)) {
        Serial.println("e-paper: BUSY stopped answering — refresh abandoned");
        panelSleep();
        busEnd();
        parkPanel();
        present = false;
        return false;
    }

    // Both RAM planes get the same image. 0x24 is what the panel is about to
    // show and 0x26 is what the controller treats as already on the glass;
    // writing both leaves the two in agreement, so the next update starts from
    // a true picture of the panel rather than from whatever the last one left
    // behind. The window set in bringUp() covers both writes — the address
    // counter restarts at the window origin on each RAM write command.
    writeFrame(SSD1683_WRITE_RAM_BW);
    writeFrame(SSD1683_WRITE_RAM_PREV);

    const bool updated = runUpdate();

    if (updated) {
        panelSleep();
    } else {
        abortAndSleep();
    }
    busEnd();
    parkPanel();

    last_refresh_ms = millis();

    if (!updated) {
        Serial.printf("e-paper: the update never released BUSY within %lu ms — "
                      "image may be incomplete; %lu ms total, panel asleep "
                      "and parked\n",
                      (unsigned long)UPDATE_TIMEOUT_MS,
                      (unsigned long)(last_refresh_ms - start));
        return false;
    }

    Serial.printf("e-paper: refreshed %u lines in %lu ms, panel asleep "
                  "and parked\n",
                  count, (unsigned long)(last_refresh_ms - start));
    return true;
}

bool epaperShowLines(const char *const *lines, uint8_t count, bool inverted) {
    return refresh(lines, count, inverted);
}

bool epaperShowBlank(bool black) {
    // No lines at all: refresh() clears the frame, draws nothing over it and
    // leaves out the heading rule, then turns the empty field over if a black
    // screen was asked for.
    return refresh(nullptr, 0, black);
}

// What a refresh costs, and why the interval is a power decision as much as a
// safety one: ~8 mA for the couple of seconds the panel is driven, about
// 6.7 uAh per full refresh. At one refresh every 180 s that averages ~134 uA —
// far and away the largest consumer in a receiver that otherwise idles at
// ~4.5 uA. The finished firmware refreshes on a five-minute cadence and skips
// redraws that would produce an identical scene
// (_spec/hardware-architecture.md section 11); this experiment deliberately
// refreshes as often as the panel allows, because watching it change is the
// point.
