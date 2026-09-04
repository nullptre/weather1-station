#include <Arduino.h>
#include <SPI.h>
#include <nrf_gpio.h>

#include "cc1101.h"

// The traps this file is shaped around — SPIM3's anomaly 195, EasyDMA's
// refusal to transmit from flash, and three CC1101 behaviours that fail
// silently — are collected in
// _spec/lessons-learned/cc1101-over-nrf52840-spi.md.

// --- Pins ---------------------------------------------------------------------
//
// From _spec/receiver-wiring.md, which gives the radio the same three pads a
// transmitter uses. SCK/MISO/MOSI are fixed by the board at D8/D9/D10
// (P1.13/P1.14/P1.15) and reach the radio through the core's `SPI` object;
// only these are ours to choose. GDO2 goes to D2 and is unused so far.
static const uint8_t PIN_CC1101_CSN  = D7;  // P1.12, active LOW
static const uint8_t PIN_CC1101_GDO0 = D6;  // P1.11, packet status, IOCFG0

// SPI mode 0, MSB first. The CC1101 accepts 6.5 MHz for burst access and
// 9 MHz for single access (datasheet Table 15), so 4 MHz has margin at both.
static const uint32_t CC1101_SPI_HZ = 4000000;

// --- Header byte, strobes, registers ------------------------------------------
//
// Every access starts with one header byte: bit 7 read/write, bit 6 burst,
// bits 5:0 address (datasheet section 10.1). Note that the command strobes and
// the status registers share addresses 0x30-0x3D — the burst bit is what tells
// them apart, which is why a status register *must* be read with 0xC0 and not
// with 0x80. Reading one with 0x80 executes a strobe instead.
static const uint8_t CC1101_WRITE_BURST = 0x40;
static const uint8_t CC1101_READ_SINGLE = 0x80;
static const uint8_t CC1101_READ_BURST  = 0xC0;

static const uint8_t CC1101_SRES  = 0x30;  // reset
static const uint8_t CC1101_STX   = 0x35;  // enable TX
static const uint8_t CC1101_SIDLE = 0x36;  // leave TX/RX, go to IDLE
static const uint8_t CC1101_SPWD  = 0x39;  // power down when CSN goes high
static const uint8_t CC1101_SFTX  = 0x3B;  // flush the TX FIFO (IDLE only)

static const uint8_t CC1101_PARTNUM   = 0x30;  // status regs — read with 0xC0
static const uint8_t CC1101_VERSION   = 0x31;
static const uint8_t CC1101_MARCSTATE = 0x35;
static const uint8_t CC1101_PATABLE   = 0x3E;
static const uint8_t CC1101_TXFIFO    = 0x3F;

static const uint8_t MARCSTATE_IDLE = 0x01;

// --- Configuration ------------------------------------------------------------
//
// Registers 0x00..0x2E in address order, so the table index *is* the address.
// 433.92 MHz, GFSK, 38.4 kBaud, 20.6 kHz deviation, 101.5 kHz channel filter —
// the SmartRF Studio starting point for this band, and the bitrate
// hardware-architecture.md section 18 assumes when it works out a ~4 ms packet.
//
// The entries this firmware actually depends on, rather than inherits:
//
//   IOCFG0  0x06  GDO0 asserts when the sync word has been sent and de-asserts
//                 at the end of the packet. That pair of edges is how the TX
//                 is timed below, and it is the pin receiver-wiring.md
//                 gives to D6.
//   IOCFG1  0x2E  3-state, and not optional: GDO1 is multiplexed onto MISO, so
//                 anything else here fights the SPI bus.
//   IOCFG2  0x2E  3-state. A receiver wires GDO2 to D2 for carrier sense,
//                 but nothing here configures or reads it yet.
//   FREQ2/1/0     433.919830 MHz with the module's 26 MHz crystal:
//                 FREQ = f_carrier x 2^16 / 26 MHz = 0x10B071.
//   PKTCTRL0 0x05 variable length, CRC on, whitening off. The first FIFO byte
//                 is the length, which is what makes a random-length packet
//                 one write rather than a register change.
//   MCSM1   0x30  TXOFF_MODE = IDLE, so the chip parks itself in IDLE after
//                 the packet instead of hanging in TX — and IDLE is the only
//                 state SPWD may be issued from.
//   MCSM0   0x18  FS_AUTOCAL = 01: calibrate on every IDLE -> TX. Required
//                 here, because sleeping between packets loses the
//                 calibration. PO_TIMEOUT = 10 (64 counts) is TI's
//                 recommendation when the chip is used with SLEEP.
//   FIFOTHR 0x47  ADC_RETENTION = 1, TI's fix for sensitivity loss after
//                 waking from SLEEP with a narrow filter. Costs nothing in TX;
//                 set now so the eventual RX path inherits it.
//
// This table lives in flash and is deliberately never handed to SPI.transfer()
// — see writeReg() for why that would silently do nothing.
static const uint8_t CC1101_CONFIG[] = {
    0x2E,  // 0x00 IOCFG2    GDO2: 3-state (D2, carrier sense, unused so far)
    0x2E,  // 0x01 IOCFG1    GDO1: 3-state (shared with MISO)
    0x06,  // 0x02 IOCFG0    GDO0: asserted from sync word to end of packet
    0x47,  // 0x03 FIFOTHR   ADC retention on, FIFO threshold 33/32
    0xD3,  // 0x04 SYNC1
    0x91,  // 0x05 SYNC0
    0x3D,  // 0x06 PKTLEN    max length in variable-length mode
    0x04,  // 0x07 PKTCTRL1  append RSSI/LQI status, no address check
    0x05,  // 0x08 PKTCTRL0  variable length, CRC on, no whitening
    0x00,  // 0x09 ADDR
    0x00,  // 0x0A CHANNR
    0x06,  // 0x0B FSCTRL1   IF 152 kHz
    0x00,  // 0x0C FSCTRL0
    0x10,  // 0x0D FREQ2     433.919830 MHz
    0xB0,  // 0x0E FREQ1
    0x71,  // 0x0F FREQ0
    0xCA,  // 0x10 MDMCFG4   channel filter 101.5 kHz
    0x83,  // 0x11 MDMCFG3   38.383 kBaud
    0x13,  // 0x12 MDMCFG2   GFSK, 30/32 sync bits
    0x22,  // 0x13 MDMCFG1   4-byte preamble, no FEC
    0xF8,  // 0x14 MDMCFG0   200 kHz channel spacing
    0x35,  // 0x15 DEVIATN   20.6 kHz
    0x07,  // 0x16 MCSM2
    0x30,  // 0x17 MCSM1     TXOFF/RXOFF -> IDLE
    0x18,  // 0x18 MCSM0     auto-calibrate IDLE -> TX/RX, PO_TIMEOUT 64
    0x16,  // 0x19 FOCCFG
    0x6C,  // 0x1A BSCFG
    0x43,  // 0x1B AGCCTRL2
    0x40,  // 0x1C AGCCTRL1
    0x91,  // 0x1D AGCCTRL0
    0x87,  // 0x1E WOREVT1
    0x6B,  // 0x1F WOREVT0
    0xFB,  // 0x20 WORCTRL
    0x56,  // 0x21 FREND1
    0x10,  // 0x22 FREND0    PA_POWER = 0, so only PATABLE[0] is ever used
    0xE9,  // 0x23 FSCAL3
    0x2A,  // 0x24 FSCAL2
    0x00,  // 0x25 FSCAL1
    0x1F,  // 0x26 FSCAL0
    0x41,  // 0x27 RCCTRL1
    0x00,  // 0x28 RCCTRL0
    0x59,  // 0x29 FSTEST
    0x7F,  // 0x2A PTEST
    0x3F,  // 0x2B AGCTEST
    0x81,  // 0x2C TEST2
    0x35,  // 0x2D TEST1
    0x09,  // 0x2E TEST0     VCO high-current option off, for 433 MHz
};

// Output power, PATABLE index 0. TI's recommended settings for the 433 MHz
// band, with the TX current each one costs (datasheet Table 4):
//
//   0x12 = -30 dBm (11.9 mA)   0x34 = -10 dBm (14.5 mA)   0xC8 = +5  dBm (25.8 mA)
//   0x0E = -20 dBm (12.6 mA)   0x60 =  -5 dBm (16.6 mA)   0xC0 = +10 dBm (29.2 mA)
//   0x1D = -15 dBm (13.1 mA)   0x84 =   0 dBm (16.9 mA)
//
// 0 dBm is the experiment's default: it exercises the PA and the supply
// without needing a well-matched antenna to be safe, and it keeps this sketch
// far inside any 433 MHz ISM power limit. An outdoor unit will want 0xC0; the
// indoor one deliberately less (devices.md section 2).
//
// Only index 0 survives a trip through SLEEP — the rest of the PATABLE is lost
// (datasheet section 10.6). FREND0 above selects index 0 and nothing else, so
// that costs nothing here, but it is the trap waiting for anyone who adds
// power ramping or OOK later.
static const uint8_t CC1101_PA_POWER = 0x84;  // 0 dBm

// Payload size drawn per packet, excluding the length byte the FIFO wants
// first. ~20 bytes is what hardware-architecture.md section 18 budgets for a
// real measurement packet.
static const uint8_t PAYLOAD_MIN = 8;
static const uint8_t PAYLOAD_MAX = 24;

static bool present = false;

// --- Bus plumbing -------------------------------------------------------------

static inline void select()   { digitalWrite(PIN_CC1101_CSN, LOW); }
static inline void deselect() { digitalWrite(PIN_CC1101_CSN, HIGH); }

// The chip drives SO (= MISO) high until its crystal oscillator is stable, so
// every access begins by pulling CSN low and waiting for SO to fall (datasheet
// section 10.1). Out of SLEEP that wait is the crystal start-up, on the order
// of 150-240 us; in any other state it is immediate.
//
// This handshake cannot detect a missing module: nrfx puts an internal
// pull-down on MISO (NRFX_SPIM_MISO_PULL_CFG = 1 in the core's nrfx_config.h),
// so an undriven line reads LOW straight away and the wait passes vacuously.
// Reading VERSION is what actually proves a chip is on the other end.
static bool waitMisoLow(uint32_t timeout_us) {
    const uint32_t start = micros();
    while (digitalRead(PIN_SPI_MISO) == HIGH) {
        if (micros() - start > timeout_us) {
            return false;
        }
    }
    return true;
}

static bool selectAndWaitReady(uint32_t timeout_us = 5000) {
    select();
    if (waitMisoLow(timeout_us)) {
        return true;
    }
    deselect();
    return false;
}

// Command strobes carry no data; the byte the chip returns is its status byte.
// SPWD in particular only takes effect when CSN goes high again, which the
// deselect() here is.
static uint8_t strobe(uint8_t cmd) {
    if (!selectAndWaitReady()) {
        return 0xFF;
    }
    const uint8_t status = SPI.transfer(cmd);
    deselect();
    return status;
}

// --- Why every write below is one byte at a time ------------------------------
//
// The nRF52840's SPIM is an EasyDMA peripheral and EasyDMA can only address
// RAM. Handing it a pointer into flash — which is exactly what a `static const`
// table like CC1101_CONFIG is — makes nrfx_spim_xfer() return
// NRFX_ERROR_INVALID_ADDR without transferring anything
// (nrfx/drivers/src/nrfx_spim.c:550), and the Arduino wrapper discards that
// return value (libraries/SPI/SPI.cpp:222). The result is a burst write that
// silently does nothing at all and a radio that keeps its reset defaults.
//
// SPI.transfer(uint8_t) is immune because it copies its argument to the stack
// first, so single-register writes are the safe way to push a flash-resident
// table. 47 registers cost about 200 us, once at boot.
static void writeReg(uint8_t addr, uint8_t value) {
    if (!selectAndWaitReady()) {
        return;
    }
    SPI.transfer(addr);
    SPI.transfer(value);
    deselect();
}

static uint8_t readReg(uint8_t addr) {
    if (!selectAndWaitReady()) {
        return 0;
    }
    SPI.transfer(addr | CC1101_READ_SINGLE);
    const uint8_t value = SPI.transfer(0);
    deselect();
    return value;
}

static uint8_t readStatusRegOnce(uint8_t addr) {
    if (!selectAndWaitReady()) {
        return 0;
    }
    SPI.transfer(addr | CC1101_READ_BURST);
    const uint8_t value = SPI.transfer(0);
    deselect();
    return value;
}

// A status register can change *while* it is being clocked out, which yields a
// value that was never valid — the SPI read is not synchronised to the radio's
// internal clock. TI's errata note for the CC1101 says to read until two
// consecutive reads agree. Cheap, so it applies to all of them.
static uint8_t readStatusReg(uint8_t addr) {
    uint8_t previous = readStatusRegOnce(addr);
    for (uint8_t attempt = 0; attempt < 8; attempt++) {
        const uint8_t current = readStatusRegOnce(addr);
        if (current == previous) {
            return current;
        }
        previous = current;
    }
    return previous;
}

// The FIFO is the one place a burst is worth having, and it is safe: the
// payload is a stack array, so EasyDMA can reach it. rx_buf is null because the
// two-argument transfer() overload reads back into the same buffer it sent
// from, which would destroy the payload we want to print afterwards.
static void writeFifoBurst(const uint8_t *data, uint8_t len) {
    if (!selectAndWaitReady()) {
        return;
    }
    SPI.transfer(CC1101_TXFIFO | CC1101_WRITE_BURST);
    SPI.transfer(data, nullptr, len);
    deselect();
}

// --- Bringing the bus up and taking it back down ------------------------------
//
// The SPI peripheral is started per use and stopped again, rather than left
// running: this board's `SPI` object is SPIM3, and SPIM3 is subject to
// nRF52840 anomaly 195 — it keeps drawing current after being disabled. The
// workaround is an undocumented register poke that lives *only* in
// nrfx_spim_uninit() (nrfx/drivers/src/nrfx_spim.c:456), which is reached by
// SPI.end() and not by SPI.endTransaction(). endTransaction() clears ENABLE
// and leaves the leak in place, so it is not a substitute. This is the same
// shape of trap as QSPI anomaly 122, one peripheral over.
static void busBegin() {
    pinMode(PIN_CC1101_CSN, OUTPUT);
    digitalWrite(PIN_CC1101_CSN, HIGH);  // deselected before the bus exists
    pinMode(PIN_CC1101_GDO0, INPUT);
    SPI.begin();
    SPI.beginTransaction(SPISettings(CC1101_SPI_HZ, MSBFIRST, SPI_MODE0));
}

static void busEnd() {
    SPI.endTransaction();
    SPI.end();  // anomaly 195 workaround; also resets MISO to input-disconnected

    // SPI.end() leaves SCK and MOSI as outputs holding whatever level the last
    // transfer left. Park them low — SCK low is the idle level SPI mode 0
    // expects, and both are inputs on the radio, so driving them costs nothing
    // on either side.
    pinMode(PIN_SPI_SCK, OUTPUT);
    digitalWrite(PIN_SPI_SCK, LOW);
    pinMode(PIN_SPI_MOSI, OUTPUT);
    digitalWrite(PIN_SPI_MOSI, LOW);

    // GDO0 goes back to the GPIO reset state: input, input buffer
    // disconnected, no pull. What the CC1101 does with that pin in SLEEP is not
    // specified, and an input buffer looking at a floating pin is the one
    // configuration that can draw real current on a 5 uA budget. Disconnecting
    // the buffer costs nothing and is correct whether the radio drives the line
    // or releases it.
    nrf_gpio_cfg_default(g_ADigitalPinMap[PIN_CC1101_GDO0]);

    // CSN stays an output held HIGH: the radio must remain deselected, and
    // pulling CSN low is precisely what wakes it out of SLEEP.
}

// IDLE first, because SPWD is only accepted from IDLE — and leaving TX is not
// instant, so the state is polled rather than assumed. A strobe issued a few
// microseconds too early is silently dropped and leaves the radio in IDLE at
// ~1.7 mA, which is 340x the entire transmitter idle budget and the single
// most expensive thing this firmware could get wrong.
//
// Every exit path from a transmission runs through here, including the
// failure ones.
static bool radioSleep() {
    strobe(CC1101_SIDLE);

    const uint32_t start = micros();
    while (readStatusReg(CC1101_MARCSTATE) != MARCSTATE_IDLE) {
        if (micros() - start > 5000) {
            Serial.println("CC1101: WARNING — did not reach IDLE, SPWD may be "
                           "ignored and the radio left at ~1.7 mA");
            return false;
        }
    }

    strobe(CC1101_SPWD);  // takes effect on the CSN rising edge inside strobe()
    return true;
}

// --- Public interface ---------------------------------------------------------

bool cc1101Present() {
    return present;
}

bool cc1101Begin() {
    present = false;
    busBegin();

    // Manual reset (datasheet section 19.1.2): toggle CSN, leave it high for
    // at least 40 us, then strobe SRES and wait for SO to fall a second time,
    // which is the chip reporting the reset finished.
    deselect();
    delayMicroseconds(5);
    select();
    delayMicroseconds(10);
    deselect();
    delayMicroseconds(45);

    bool reset_ok = false;
    if (selectAndWaitReady()) {
        SPI.transfer(CC1101_SRES);
        reset_ok = waitMisoLow(10000);
        deselect();
    }

    const uint8_t partnum = readStatusReg(CC1101_PARTNUM);
    const uint8_t version = readStatusReg(CC1101_VERSION);

    // An absent chip reads as all-zero or all-ones on a line held by nothing
    // but the SPIM's internal pull-down. Genuine parts report 0x14 here;
    // 0x04 and 0x17 turn up on clones, so the check is "answered at all"
    // rather than an exact match.
    if (!reset_ok || version == 0x00 || version == 0xFF) {
        Serial.printf("CC1101: not detected (reset %s, PARTNUM 0x%02X, VERSION 0x%02X) "
                      "— radio steps will be skipped\n",
                      reset_ok ? "ok" : "timed out", partnum, version);
        busEnd();
        return false;
    }

    for (uint8_t addr = 0; addr < sizeof(CC1101_CONFIG); addr++) {
        writeReg(addr, CC1101_CONFIG[addr]);
    }
    writeReg(CC1101_PATABLE, CC1101_PA_POWER);

    // Read the whole configuration back. This is the real proof the link works
    // in both directions — VERSION alone only shows the chip can talk, not that
    // what we sent arrived. It also catches the EasyDMA trap described at
    // writeReg() if anyone later "optimises" those writes into a burst.
    uint8_t mismatches = 0;
    uint8_t first_bad  = 0;
    for (uint8_t addr = 0; addr < sizeof(CC1101_CONFIG); addr++) {
        if (readReg(addr) != CC1101_CONFIG[addr]) {
            if (mismatches == 0) {
                first_bad = addr;
            }
            mismatches++;
        }
    }

    if (mismatches != 0) {
        Serial.printf("CC1101: WARNING — %u of %u config registers read back wrong "
                      "(first at 0x%02X: wrote 0x%02X, read 0x%02X)\n",
                      mismatches, (unsigned)sizeof(CC1101_CONFIG), first_bad,
                      CC1101_CONFIG[first_bad], readReg(first_bad));
    }

    radioSleep();
    busEnd();

    present = true;
    Serial.printf("CC1101: PARTNUM 0x%02X, VERSION 0x%02X, %u config registers verified\n",
                  partnum, version, (unsigned)sizeof(CC1101_CONFIG) - mismatches);
    Serial.printf("CC1101: 433.92 MHz GFSK, 38.4 kBaud, PATABLE[0] 0x%02X, now in SLEEP\n",
                  CC1101_PA_POWER);
    return true;
}

bool cc1101SendRandomPacket(uint32_t cycle) {
    if (!present) {
        Serial.printf("cycle %lu: no radio, skipping transmission\n",
                      (unsigned long)cycle);
        return false;
    }

    busBegin();

    // Waking from SLEEP is nothing but CSN low plus the SO handshake. Give it a
    // longer budget than a normal access: this is where the crystal starts.
    if (!selectAndWaitReady(10000)) {
        Serial.printf("cycle %lu: CC1101 did not wake (SO stayed high)\n",
                      (unsigned long)cycle);
        busEnd();
        return false;
    }
    deselect();

    // A stale FIFO would prepend garbage to the packet, and SFTX is only legal
    // from IDLE.
    strobe(CC1101_SIDLE);
    strobe(CC1101_SFTX);

    // Random length, random contents. random() was seeded from a floating ADC
    // pin in setup(), so this differs per boot rather than replaying one
    // sequence. The buffer is on the stack deliberately — see writeFifoBurst().
    const uint8_t len = (uint8_t)random(PAYLOAD_MIN, PAYLOAD_MAX + 1);
    uint8_t packet[1 + PAYLOAD_MAX];
    packet[0] = len;  // variable-length mode: the FIFO wants the count first
    for (uint8_t i = 0; i < len; i++) {
        packet[1 + i] = (uint8_t)random(0, 256);
    }
    writeFifoBurst(packet, (uint8_t)(len + 1));

    const uint32_t t_strobe = micros();
    strobe(CC1101_STX);

    // GDO0 rises when the sync word has gone out — after the frequency
    // synthesizer calibration MCSM0 asks for and the four preamble bytes — and
    // falls at the end of the packet. The gap between the two edges is the
    // payload's air time, which is the number the power budget cares about.
    //
    // Polling burns CPU for those few milliseconds. That is acceptable in an
    // experiment and is the one thing a production transmitter should change:
    // hardware-architecture.md section 19 has the MCU sleeping through the
    // transmission on this very pin's interrupt.
    //
    // Both edges are timestamped with micros(), which on this core advances in
    // steps of 976.6 us, so the startup and air-time figures printed below carry
    // about a millisecond of uncertainty and cannot resolve anything shorter
    // than that. The timeouts are milliseconds wide, so they are unaffected.
    // _spec/lessons-learned/time-is-counted-in-ticks.md has the details.
    const uint32_t sync_timeout_us = 20000;
    const uint32_t done_timeout_us = 50000;

    uint32_t start = micros();
    while (digitalRead(PIN_CC1101_GDO0) == LOW) {
        if (micros() - start > sync_timeout_us) {
            Serial.printf("cycle %lu: CC1101 never started transmitting "
                          "(GDO0 stayed low, MARCSTATE 0x%02X)\n",
                          (unsigned long)cycle, readStatusReg(CC1101_MARCSTATE));
            strobe(CC1101_SIDLE);
            strobe(CC1101_SFTX);
            radioSleep();
            busEnd();
            return false;
        }
    }
    const uint32_t t_sync = micros();

    start = micros();
    while (digitalRead(PIN_CC1101_GDO0) == HIGH) {
        if (micros() - start > done_timeout_us) {
            Serial.printf("cycle %lu: CC1101 transmission did not finish "
                          "(GDO0 stuck high, MARCSTATE 0x%02X)\n",
                          (unsigned long)cycle, readStatusReg(CC1101_MARCSTATE));
            strobe(CC1101_SIDLE);
            strobe(CC1101_SFTX);
            radioSleep();
            busEnd();
            return false;
        }
    }
    const uint32_t t_done = micros();

    // MCSM1 parks the chip in IDLE after the packet. Anything else means the
    // FIFO underflowed or the strobe was lost, and is worth seeing.
    const uint8_t marcstate = readStatusReg(CC1101_MARCSTATE);

    radioSleep();
    busEnd();

    Serial.printf("cycle %lu: CC1101 sent %u B, startup %lu us, air %lu us, "
                  "MARCSTATE 0x%02X%s, radio in SLEEP:",
                  (unsigned long)cycle, len,
                  (unsigned long)(t_sync - t_strobe),
                  (unsigned long)(t_done - t_sync),
                  marcstate,
                  marcstate == MARCSTATE_IDLE ? "" : " (expected 0x01 IDLE)");
    for (uint8_t i = 0; i < len; i++) {
        Serial.printf(" %02X", packet[1 + i]);
    }
    Serial.println();

    return marcstate == MARCSTATE_IDLE;
}

// Measuring what the radio costs at idle: the CC1101's own SLEEP current is
// ~0.2 uA, small enough that the interesting question is not the chip but the
// module it is soldered to. Cheap CC1101 breakouts sometimes carry a power LED,
// which is roughly 1 mA — five thousand times the chip's sleep current and
// enough to swamp every saving this firmware makes. Look at the board before
// blaming the firmware; see
// _spec/lessons-learned/breakout-boards-are-not-their-chips.md.
//
// As everywhere else in this experiment, the measurement only means anything on
// battery with USB unplugged.
