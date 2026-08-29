# Weather Station — Device List

## System Overview

The weather station consists of:

- 2 × outdoor transmitter units
- 1 × indoor receiver/display unit

### Sensor Placement — Current Design

This is a deliberate decision, not an oversight:

| Measurement | Transmitters | Receiver |
|---|:---:|:---:|
| Temperature / humidity (SHT45) | ✅ yes | ❌ **no** |
| Atmospheric pressure (BMP390) | ❌ **no** | ✅ yes |

Rationale: pressure is a whole-locality quantity, so one indoor sensor
is sufficient; temperature and humidity are what actually differ
between the two outdoor sites.

> **This may change later.** If a local indoor temperature/humidity
> reading is added, the receiver gains a third SHT45 on its existing
> I²C bus (address 0x44, no conflict with the BMP390 at 0x77) and
> consumes **no additional GPIO**. The change is cheap by design.

---

## 1. Outdoor Transmitter Unit

Two identical transmitter units are used.

### Microcontroller

- **Seeed Studio XIAO nRF52840 Sense**
  - MCU: Nordic nRF52840 (Cortex-M4F, 64 MHz, 1 MB flash, 256 KB RAM)
  - Logic voltage: 3.3 V
  - USB-C interface
  - PlatformIO board: `seeed-xiao-afruitnrf52-nrf52840-sense`
  - Selected for low-power operation (~2.4 µA System OFF, achievable
    only with the QSPI flash powered down — see hardware-architecture.md §3.1)
  - Has a 32.768 kHz crystal (`USE_LFXO`), which the transmission
    scheduling depends on

### Radio Module

- **CC1101 433 MHz RF transceiver module**
  - SPI interface
  - Supply/logic: 3.3 V only (1.8–3.6 V, **not 5 V tolerant**)
  - RX ≈ 15–17 mA, TX ≈ 34 mA at max power, SLEEP ≈ 200 nA
  - Used to transmit measurements to the indoor receiver
  - External 433 MHz antenna
  - GDO0 wired to a GPIO for interrupt-driven operation

### Temperature and Humidity Sensor

- **Adafruit STEMMA QT SHT45**
  - Sensor: Sensirion SHT45
  - Interface: I²C, address **0x44 (fixed, cannot be changed)**
  - Supply: 1.08–3.6 V, idle ≈ 0.4 µW
  - Measures temperature and relative humidity
  - STEMMA QT / Qwiic connector

**No pressure sensor in the transmitters** (see Sensor Placement above).

### Power Supply

- **3 × AAA primary lithium batteries (or NiMH rechargeable)**
  - Nominal pack voltage: 4.5 V lithium / 3.6 V NiMH
  - Lithium primary cells sit near 1.8 V open-circuit when fresh, so a
    fresh pack can reach ≈ 5.4 V. Confirm the regulator's absolute
    maximum input before first power-up.
  - Intended for outdoor operation; lithium primaries are strongly
    preferred over alkaline for sub-zero temperatures

### Voltage Regulator

See the shared **Voltage Regulator** section below. This is the
transmitter's single largest power decision: with no display to drive,
~80 % of a transmitter's energy goes to idle, and a high-Iq regulator
would be most of that (hardware-architecture.md §16.4).

---

## 2. Indoor Receiver / Display Unit

One receiver unit is used.

### Microcontroller

- **Seeed Studio XIAO nRF52840 Sense**
  - Same part as the transmitters (see above)
  - Receives and processes measurements
  - Stores calibration/configuration data
  - GPIO budget is **exactly full**: 11 signals into 11 pads, zero spare
    (see hardware-architecture.md §12)

### Radio Module

- **CC1101 433 MHz RF transceiver module**
  - Same part as the transmitters
  - Receives data from both outdoor transmitters
  - External 433 MHz antenna

### Pressure Sensor

- **Waveshare BMP390 Module**
  - Interface: I²C, address **0x77** by default (0x76 selectable via a
    solder pad)
  - Onboard level translator, 3.3 V / 5 V compatible — operate at 3.3 V
  - Currently the **only** device on the receiver's I²C bus

**No temperature/humidity sensor in the receiver** (see Sensor Placement
above).

### Display

- **Waveshare 4.2-inch e-Paper display**
  - Board revision: Rev 2.2 (V2.1+ includes the level-shifting circuit)
  - Interface: SPI, shares SCK/MOSI with the CC1101
  - Requires 4 dedicated GPIOs: CS, DC, RST, BUSY
  - Panel working voltage **3.3 V** — this is the component least
    tolerant of a sagging supply rail, and drives the regulator choice
  - Standby < 0.017 mW (≈ 5 µA); refresh 26.4 mW (≈ 8 mA) for ≈ 3 s

  ⚠️ **Handling rules — violating these permanently destroys the panel.**
  The firmware must send the sleep command after *every* refresh, keep
  refreshes **at least 180 s apart**, and refresh **at least once every
  24 hours**. Full details in hardware-architecture.md §11.

### Power Supply

- **3 × AA batteries**
  - Used as the receiver's primary power source
  - Alkaline discharge curve: 4.5 V fresh → ~3.0 V exhausted

---

## 3. Voltage Regulator — All Three Units

- **TPS63900 buck-boost converter, 3.3 V output** *(recommended —
  not yet purchased or validated)*
  - Input range: **1.8–5.5 V**
  - Efficiency at a 10 µA load: **≈ 92 %** — this, not quiescent
    current, is what sets standby drain at our idle load. See
    hardware-architecture.md §16.2.
  - Output current: up to 400 mA (peak system demand is ≈ 50 mA, so
    ample headroom)
  - TI explicitly lists **3S alkaline** as a target battery
    configuration, which is exactly the receiver's pack

### What each unit actually requires

One part for all three units is the simplest BOM, but it is a
recommendation and not a hard requirement — the two device types need
different things from it (hardware-architecture.md §16.5):

| | Receiver | Transmitter |
|---|---|---|
| Must hold 3.3 V down to 3.0 V in | **yes** — the e-paper panel | no — nothing in it cares |
| Low quiescent current | desirable, ~15 % of runtime | **decisive**, ~80 % of its budget |
| TPS63802 (11 µA Iq) | acceptable — costs ~5 % of runtime | poor — 8.5 yr vs shelf-life-limited |
| TLV62569 (35 µA, buck only) | **no** — fails the voltage range | **no** — 3.4 yr vs a decade |

If only a limited number of low-Iq parts can be sourced, they belong in
the **transmitters**, not the receiver.

### Why not the TLV62569

The TLV62569 is unsuitable on two independent grounds:

1. **Buck-only, ~3.4 V minimum input for a 3.3 V output.** Three
   alkaline AA cells fall below 3.4 V at roughly 60–70 % of capacity
   used. Below that the output simply follows the battery downward. The
   MCU, CC1101 and SHT45 all tolerate the sag; **the e-paper panel does
   not.** This is the more serious of the two faults, and it disqualifies
   the part for the receiver on its own.
2. **Quiescent current 35 µA.** Against a receiver that idles at ~11 µA
   and a transmitter that draws ~5.7 µA in total, the regulator becomes
   the largest consumer in either device.

The TPS63900 fixes both: it holds 3.3 V across the entire 4.5 V → 3.0 V
discharge curve, and it replaces the fixed 35 µA draw with roughly 8 %
conversion loss on a ~10 µA load — on the order of 1 µA instead of 35.

> **Practical caveat.** The TPS63900 is a QFN/SOT-563-class part, not
> commonly sold as a hobbyist breakout the way the TLV62569 is. Small
> TPS63900 breakout boards do exist from independent sellers, but
> availability should be confirmed before committing. If no suitable
> module can be sourced, the fallback is the **TPS63802** (buck-boost,
> 11 µA Iq) — it still solves the voltage-range problem, which is what
> the receiver cannot do without.

### Open item — power entry into the XIAO

How the regulated 3.3 V reaches the XIAO is **not yet decided**, and the
choice interacts with the USB-C workflow. See hardware-architecture.md
§16.1 before wiring anything.

---

## 4. Device Quantities

| Device | Quantity | Used In |
|---|---:|---|
| Seeed Studio XIAO nRF52840 Sense | 3 | 2 transmitters + receiver |
| CC1101 433 MHz module | 3 | 2 transmitters + receiver |
| 433 MHz antenna | 3 | All radio modules |
| Adafruit SHT45 (temperature/humidity) | 2 | Transmitters only |
| Waveshare BMP390 (pressure) | 1 | Receiver only |
| Waveshare 4.2" e-Paper display Rev 2.2 | 1 | Receiver |
| TPS63900 3.3 V buck-boost regulator | 3 | All units |
| AAA lithium primary battery | 6 | Transmitters (3 each) |
| AA battery | 3 | Receiver |

---

## 5. Notes and Unverified Items

- **433 MHz regulatory limits have not been checked.** Depending on
  region, the 433 MHz ISM band carries duty-cycle restrictions. A
  5-minute reporting interval is almost certainly compliant, but this
  has not been verified against local rules.
- The TPS63900 recommendation above is based on datasheet figures;
  neither availability nor real-world standby current has been measured.
- Complete-system standby current should be verified on the bench with
  USB disconnected, powered exactly as in normal battery operation.
