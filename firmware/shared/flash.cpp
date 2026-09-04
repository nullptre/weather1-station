#include "flash.h"

#include <Adafruit_SPIFlashBase.h>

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

static bool     flash_ok   = false;  // was the chip found during flashBegin()?
static uint32_t flash_size = 0;      // bytes, as reported by the chip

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
void flashSleep() {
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
void flashWake() {
    flashReleaseDeepPowerDown();
    delayMicroseconds(FLASH_WAKE_US);
    flashTransport.begin();
}

bool flashBegin() {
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
    return flash_ok;
}

bool flashPresent() {
    return flash_ok;
}

// Show that the chip really came back: ask for its JEDEC id, then read a few
// bytes from a random address. The id is the actual proof of life — an unused
// chip reads as 0xFF everywhere, so all-FF data is expected and fine; what the
// read adds is that addressing and the data path work too.
void flashVerify(uint32_t cycle) {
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
    // flashBegin(): it is the cheap way to see, from a serial monitor attached
    // at any time, whether the chip really is coming back after each sleep.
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

// Wear: a sleep/wake/read cycle is harmless to the flash. Wear-out in NOR flash
// comes from erase/program cycles (roughly 100k per sector for this chip);
// reading does not wear the array, and entering or leaving deep power-down is
// not a wear mechanism at all and has no cycle limit. Only writes would need
// rationing.
