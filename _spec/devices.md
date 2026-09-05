# Weather Station — Device List

## System Overview

The weather station consists of:

- 2 × outdoor transmitter units — **built**
- 1 × indoor receiver/display unit — **built**
- 1 × indoor transmitter unit — **planned, not built**

### Sensor Placement

All sensing happens at the transmitters. The receiver is a pure
radio-and-display node and carries no sensor at all.

| Measurement | Outdoor TX | Indoor TX | Receiver |
|---|:---:|:---:|:---:|
| Temperature / humidity (SHT45) | ✅ yes | later | ❌ **no** |
| Atmospheric pressure (BMP390) | ❌ no | ✅ yes | ❌ **no** |

Rationale: temperature and humidity are what actually differ between the
two outdoor sites, so they are measured there. Pressure is a
whole-locality quantity, so one sensor serves the whole system — and it
belongs indoors, because an outdoor barometer needs a vented enclosure,
which reads low in wind and invites condensation on the port.

**Sensors are detected at boot, not compiled in.** A transmitter probes
its I²C bus and reports whatever answers, so one firmware image serves
every unit, and fitting another sensor later needs no code variant and
no extra pin. This is why the barometer is an *optional* part of the
indoor unit rather than a fixed one.

> **The system has no pressure reading until the indoor transmitter is
> built.** The receiver will enable that unit with a compile-time
> switch; it carries no runtime logic for a transmitter that is absent
> by design. See hardware-architecture.md §19.

---

## 1. Outdoor Transmitter Unit

Two identical transmitter units are used. Pin-level wiring for every
transmitter is in
[`transmitter-wiring.md`](transmitter-wiring.md).

### Microcontroller

- **Seeed Studio XIAO nRF52840 Sense**
  - MCU: Nordic nRF52840 (Cortex-M4F, 64 MHz, 1 MB flash, 256 KB RAM)
  - Logic voltage: 3.3 V
  - USB-C interface
  - PlatformIO board: `seeed-xiao-afruitnrf52-nrf52840-sense`
  - Selected for low-power operation — 4.55 µA measured board idle in
    this firmware's System ON state, achievable only with the QSPI flash
    powered down (see hardware-architecture.md §3.1, §16.1)
  - Has a 32.768 kHz crystal (`USE_LFXO`), which the transmission
    scheduling depends on
  - GPIO is **not** tight here: 9 of 11 pads used, 2 spare
    (hardware-architecture.md §19)

### Radio Module

- **CC1101 433 MHz RF transceiver module**
  - SPI interface
  - Supply/logic: 3.3 V only (1.8–3.6 V, **not 5 V tolerant**)
  - RX ≈ 15–17 mA, TX ≈ 34 mA at max power, SLEEP ≈ 200 nA
  - Used to transmit measurements to the indoor receiver
  - External 433 MHz antenna
  - GDO0 wired to a GPIO for interrupt-driven operation
  - Transmits in its own scheduled slot, spaced tens of milliseconds
    from the others — the receiver serves every transmitter from one
    coalesced RX window, so the slot spread sets a floor under that
    window (hardware-architecture.md §18)

#### Module pinout

The boards in hand are the common 8-pin 433 MHz style, in this order:

| Pin | Signal | Also labelled | wire color |
|---:|---|---|---|
| 1 | GND | | black |
| 2 | VCC | | red |
| 3 | GDO0 | | brown |
| 4 | CSN | CS, SS | orange |
| 5 | SCK | CLK | gray |
| 6 | MOSI | SI | purple |
| 7 | MISO / GDO1 | SO | green |
| 8 | GDO2 | | yellow |

GDO1 shares pin 7 with MISO and is therefore unusable — GDO0 and GDO2
are the only status lines available. Ground and supply are adjacent at
one end, so a header seated one position out feeds 3.3 V into GDO0.

**This order is a property of these boards, not of the chip.** Other
vendors' CC1101 modules arrange the same eight signals differently, so
wire a different batch by silkscreen name rather than by this table
([`transmitter-wiring.md`](transmitter-wiring.md),
[`receiver-wiring.md`](receiver-wiring.md)).

### Temperature and Humidity Sensor

- **Adafruit STEMMA QT SHT45** (PID 5665)
  - Sensor: Sensirion SHT45
  - Interface: I²C, address **0x44 (fixed, cannot be changed)**
  - Supply: 1.08–3.6 V, sensor idle ≈ 0.4 µW
  - Measures temperature and relative humidity
  - STEMMA QT / Qwiic connector
  - **The board draws ~190 µA, not 0.4 µW** — an AP2127K LDO and a
    hard-wired power LED sit alongside the sensor, and neither is in the
    Sensirion datasheet. Its rail is switched for that reason
    (`lessons-learned/breakout-boards-are-not-their-chips.md`)

**No pressure sensor in the outdoor units** — the barometer belongs to
the indoor transmitter (section 2).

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

## 2. Indoor Transmitter Unit — Planned, Not Built

One indoor transmitter carries the system's barometer. **It is specified
here and not built.** The current hardware is two outdoor transmitters
and the receiver.

It is the same unit as an outdoor transmitter with a different sensor
fitted, running the same firmware image, because sensors are detected at
boot:

- **Seeed Studio XIAO nRF52840 Sense** — same part as every other unit
- **CC1101 433 MHz module** and antenna — same part, but run at
  **reduced output power**. Indoors, a metre from the receiver, +10 dBm
  arrives at roughly −5 to −15 dBm: near the top of the CC1101's usable
  input range, where the receiver's front end can be desensitised.
  Turning it down costs almost nothing, since TX is a small part of a
  transmitter's budget.
- **Waveshare BMP390 module** *(optional)*
  - Interface: I²C, address **0x77** (0x76 selectable via a solder pad)
  - Onboard level translator, 3.3 V / 5 V compatible — operate at 3.3 V
  - Provides its own bus pull-up resistors
  - Its ~2 µA standby is a chip figure, unmeasured, and does not cover
    that translator. It costs nothing anyway: the module sits behind the
    switched sensor rail every transmitter carries
    (hardware-architecture.md §8).
- **3 × AAA primary lithium batteries** and a regulator, exactly as the
  outdoor units

### Planned Extensions

This unit's I²C bus and two spare pads are the system's expansion path:

- An **indoor SHT45** (0x44) for local temperature and humidity — no
  address conflict with the BMP390, no additional GPIO, no firmware
  variant.
- Any further I²C sensor, on the same terms.

### What Must Not Wait For It

Its **device ID and transmission slot are reserved now**, before the
outdoor units are flashed. Slot allocation is part of the on-air
schedule, so changing it afterwards means reflashing every unit in the
system (hardware-architecture.md §19, §20).

---

## 3. Indoor Receiver / Display Unit

One receiver unit is used. Pin-level wiring for everything below is in
[`receiver-wiring.md`](receiver-wiring.md).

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
  - Receives data from every transmitter in one coalesced RX window
  - External 433 MHz antenna
  - **Two** status lines wired, one GPIO each: **GDO0** for packet
    received, **GDO2** for carrier sense. GDO2 is what lets the receiver
    tell a collision from a genuine sync loss, so a one-off collision
    does not trigger a costly acquisition window
    (hardware-architecture.md §6). Two is all there are — GDO1 shares a
    pin with MISO (see the pinout in section 1).

### Sensors

**None.** The receiver measures nothing; every reading arrives over the
radio link. It has no external I²C bus at all, which is what frees the
two pads carrying the e-paper's rail switch and DC line.

### Display

- **Waveshare 4.2-inch e-Paper display**
  - Board revision: Rev 2.2 (V2.1+ includes the level-shifting circuit)
  - Interface: SPI, shares SCK/MOSI with the CC1101
  - Requires 5 dedicated GPIOs: CS, DC, RST, BUSY, and the rail switch
  - Panel working voltage **3.3 V** — this is the component least
    tolerant of a sagging supply rail, and drives the regulator choice
  - Standby < 0.017 mW (≈ 5 µA); refresh 26.4 mW (≈ 8 mA) for ≈ 3 s

- **Load switch on the display's 3.3 V rail**, driven by a GPIO
  - The < 0.017 mW figure above is the *panel's*. The Waveshare carrier
    board around it — controller, level shifters, boost circuitry — is
    not covered by it, and boards of this class commonly draw tens of
    microamps with no way to shut them down. Switching the rail makes
    the question moot instead of answering it.
  - It is also a hardware backstop for the sleep rule below: the panel
    is destroyed permanently if firmware ever fails to sleep it.
  - **Must default to off.** GPIOs reset floating, so a gate pull-up on
    a discrete P-channel high-side FET (or a pull-down on an enable-high
    load-switch IC) is what keeps the panel unpowered through reset,
    brownout and boot.
  - **Park every line into the panel low while the rail is off**, or it
    back-powers itself through its input protection diodes and the
    switch saves nothing. CS, DC and RST are dedicated and can be driven
    low; SCK and MOSI are shared with the CC1101 and must toggle for
    radio traffic, so park them low when the bus is idle and fit ~1 kΩ
    series resistors in the panel's CLK and DIN branches.
  - Not yet purchased or validated.

  ⚠️ **Handling rules — violating these permanently destroys the panel.**
  The firmware must send the sleep command after *every* refresh, keep
  refreshes **at least 180 s apart**, and refresh **at least once every
  24 hours**. Full details in hardware-architecture.md §11.

#### Module pinout

The boards in hand has a heder wires shown below:

| Pin | Label | wire color |
|---:|---|---|
| 1 | VCC | gray |
| 2 | GND | brown |
| 3 | DIN | blue |
| 4 | CLK | yellow |
| 5 | CS | orange |
| 6 | DC | green |
| 7 | RST | white |
| 8 | BUSY | purple |

### Power Supply

- **3 × AA batteries**
  - Used as the receiver's primary power source
  - Alkaline discharge curve: 4.5 V fresh → ~3.0 V exhausted

---

## 4. Voltage Regulator — All Units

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

One part for every unit is the simplest BOM, but it is a recommendation
and not a hard requirement — the two device types need different things
from it (hardware-architecture.md §16.5):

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
2. **Quiescent current 35 µA.** Against a receiver that idles at ~4.5 µA
   and a transmitter that draws ~6.2 µA in total, the regulator becomes
   the largest consumer in either device by a wide margin.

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

### Power entry into the XIAO

The regulated 3.3 V reaches the XIAO at its **3V3 pin**. The BAT pads
stay unconnected — they are wired to the on-board Li-ion charger, which
would drive current into the pack or the regulator output every time
USB-C is plugged in. See hardware-architecture.md §16.1.

---

## 5. Device Quantities

### Built

| Device | Quantity | Used In |
|---|---:|---|
| Seeed Studio XIAO nRF52840 Sense | 3 | 2 outdoor TX + receiver |
| CC1101 433 MHz module | 3 | 2 outdoor TX + receiver |
| 433 MHz antenna | 3 | All radio modules |
| Adafruit SHT45 (temperature/humidity) | 2 | Outdoor TX only |
| Waveshare 4.2" e-Paper display Rev 2.2 | 1 | Receiver |
| Load switch for the e-paper rail | 1 | Receiver |
| Load switch for the sensor rail | 2 | Outdoor TX (1 each) |
| Pack-voltage divider, 2 × 4.7 MΩ + 100 nF | 2 | Outdoor TX (1 each) |
| TPS63900 3.3 V buck-boost regulator | 3 | All units |
| AAA lithium primary battery | 6 | Outdoor TX (3 each) |
| AA battery | 3 | Receiver |

### Added When the Indoor Transmitter Is Built

| Device | Quantity |
|---|---:|
| Seeed Studio XIAO nRF52840 Sense | 1 |
| CC1101 433 MHz module + antenna | 1 |
| Waveshare BMP390 (pressure) | 1 |
| TPS63900 3.3 V buck-boost regulator | 1 |
| Load switch for the sensor rail | 1 |
| Pack-voltage divider, 2 × 4.7 MΩ + 100 nF | 1 |
| AAA lithium primary battery | 3 |

---

## 6. Notes and Unverified Items

- **433 MHz regulatory limits have not been checked.** Depending on
  region, the 433 MHz ISM band carries duty-cycle restrictions. A
  5-minute reporting interval is almost certainly compliant, but this
  has not been verified against local rules.
- The TPS63900 recommendation above is based on datasheet figures;
  neither availability nor real-world standby current has been measured.
- **The Waveshare e-paper module's true standby current is unmeasured.**
  This is the reason its rail is switched rather than trusted; the
  published < 0.017 mW covers the panel, not the carrier board.
- **No module's standby current has been measured.** The Adafruit SHT45
  breakout is understood from its schematic (~190 µA) and the Waveshare
  BMP390's ~2 µA is a chip figure; both sit behind a switched rail so
  that neither has to be trusted. The CC1101 boards and whichever
  regulator breakout is sourced have not been checked for a power LED at
  all (`lessons-learned/breakout-boards-are-not-their-chips.md`).
- **No transmitter enclosure is specified.** An outdoor unit must expose
  the SHT45 to moving air while keeping rain, direct sun and standing
  condensation off it, and nothing in this project says how.
- **Transmission slot spacing must be specified in tens of
  milliseconds**, not seconds. The receiver serves every transmitter
  from one RX window, so second-scale slots would cost it more than its
  entire idle budget (hardware-architecture.md §18).
- Complete-system standby current should be verified on the bench with
  USB disconnected, powered exactly as in normal battery operation.
