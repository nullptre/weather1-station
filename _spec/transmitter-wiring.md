# Transmitter Wiring — Pin Assignment of Record

This is the pin-level map for a **transmitter**. It covers all three —
the two built outdoor units and the planned indoor one — because they are
the same board with a different sensor fitted (`devices.md` §1, §2).
`hardware-architecture.md` §19 explains the device; §16.4 works out its
power budget.

Unlike the receiver, GPIO is not tight here. The radio, the sensor bus
and the radio's two status lines take seven of the eleven pads, leaving
four. This document spends two of them — on the sensor rail switch and
on pack-voltage sense — and leaves two genuinely free.

The receiver is not covered here — see [`receiver-wiring.md`](receiver-wiring.md).

> **This is the target assignment, not a description of the built
> units.** The two outdoor transmitters are already assembled and predate
> both the rail switch and the divider. Check them against *Wiring
> Tables* below, and see *Open Items* for what changing them is worth.

## The XIAO's Pads

Board held with USB-C at the top:

``` text
              [ USB-C ]
   D0 / A0  |1            14|  5V
   D1 / A1  |2            13|  GND
   D2 / A2  |3            12|  3V3
   D3 / A3  |4            11|  D10 / MOSI
   D4 / SDA |5            10|  D9  / MISO
   D5 / SCL |6             9|  D8  / SCK
   D6 / TX  |7             8|  D7  / RX
```

D8/D9/D10 are locked to SPI and D4/D5 to I²C by the hardware, which
places the radio and the sensor bus before any choice is made. The map
below fills in around them so each module's wires stay together: the
sensor on D3--D5, the radio on D6--D10 plus D2, housekeeping on D0--D1.

## Assignment

``` text
Pad   nRF52840   Signal                          Direction
----  ---------  ------------------------------  -------------------
D0    P0.02      free — device-ID strap          input, pull-up
D1    P0.03      pack voltage sense (AIN1)       analog input
D2    P0.28      free — CC1101 GDO2              input, interrupt
D3    P0.29      sensor rail switch              output, active LOW
D4    P0.04      I²C SDA  -- sensor bus          bidirectional
D5    P0.05      I²C SCL  -- sensor bus          output
D6    P1.11      CC1101 GDO0  (packet sent/rcvd) input, polled
D7    P1.12      CC1101 CSN                      output, active LOW
D8    P1.13      SCK   -- CC1101 only            output
D9    P1.14      MISO  -- CC1101 only            input
D10   P1.15      MOSI  -- CC1101 only            output
```

D0 and D2 carry nothing today, and both are discussed under *Open Items*.
D0 is named for the thing most likely to claim it and can go to something
else instead. **D2 is held for GDO2 whether or not GDO2 is ever fitted**:
it is the receiver's GDO2 pad, and spending it here would split the
shared driver's pin constants for the sake of one line.

CC1101 CSN, GDO0 and GDO2 sit on **the same pads as on the receiver**
(D7, D6 and D2), so the shared radio driver takes the same pin constants
in both firmwares. D2 is what lets GDO2 match: D4/D5 are the sensor bus
here, and this device's other spare pad is spoken for by the device-ID
strap (*Open Items*). The receiver has the slack to meet it — its
e-paper lines are pad-agnostic, so the radio's assignment is the fixed
one on both boards.

D0--D3 are the analog-capable pads (AIN0, AIN1, AIN4, AIN5). Only one
ADC input is needed, and putting it on D1 leaves the remaining spares
usable as analog inputs if a later signal needs one. D6/D7 are the
hardware UART pads and are ordinary GPIO here: the serial console runs
over native USB CDC, not UART1.

## Wiring Tables

Every connection between the XIAO and another part, in one place. The
reasoning behind each follows in its own section below.

### XIAO ↔ CC1101

| XIAO | CC1101 | Note | wire color |
|---|---|---|---|
| 3V3 | VCC | **3.3 V only** — not 5 V tolerant, supply or signals | red |
| GND | GND | | black |
| D8 | SCK | | grey |
| D9 | MISO — also labelled SO or GDO1 | | green |
| D10 | MOSI — also labelled SI | | purple |
| D7 | CSN | plus a 100 kΩ pull-up to 3.3 V — see *Gotchas* | orange |
| D6 | GDO0 | packet sent; the MCU polls it through the few milliseconds of a transmission (`hardware-architecture.md` §19). A transmitter never receives ([`arrival-tracking.md`](arrival-tracking.md)), so the pin has only this one meaning | brown |
| D2 | GDO2 | only if fitted — see *Open Items* | yellow |
| — | ANT | 433 MHz antenna |

Silkscreen labels and header order vary between CC1101 module vendors.
**Match by name, not by position.**

### XIAO ↔ Sensor Module

The Adafruit board has a STEMMA QT socket and a 5-pin header carrying the
same nets. Either works. No cable comes with the board, so the colours
below are the jumper wires chosen for the built units.

| XIAO | Adafruit SHT45 | Header pin | wire color |
|---|---|---|---|
| *switched 3.3 V* | VIN | 1 | red — through the rail switch, below |
| — | 3Vo | 2 | leave unconnected — it is an output |
| GND | GND | 3 | black |
| D5 | SCL | 4 | white |
| D4 | SDA | 5 | blue |

**Power the module at VIN, not at 3Vo.** 3Vo is the output of the
board's own regulator; back-feeding it leaves the host-side level
shifter and its pull-ups unpowered.

### Rail Switch MOSFET

A P-channel MOSFET as a high-side switch — AO3401A, DMG2301L or similar:

| MOSFET | Connect to | wire color |
|---|---|---|
| Source | 3.3 V rail (regulator output) | red |
| Drain | sensor module VIN | red |
| Gate | **D3**, plus a 100 kΩ resistor from gate up to 3.3 V | blue |

### Pack Voltage Divider

Two 4.7 MΩ resistors in series and a 100 nF capacitor, drawn under
*Pack Voltage Sense*:

| Divider node | Connect to | wire color |
|---|---|---|
| Top of the upper 4.7 MΩ | pack + | red |
| Tap between the two 4.7 MΩ, with the 100 nF from it to GND | **D1** / AIN1 | grey |
| Bottom of the lower 4.7 MΩ and of the 100 nF | GND | black |

## The Radio

Nothing else shares this bus, so none of the receiver's shared-bus
parking rules apply here. SPI mode 0, about 4 MHz.

Driving the chip from this MCU has five traps that fail silently, three
of them costing either the whole idle budget or the whole configuration:
[`lessons-learned/cc1101-over-nrf52840-spi.md`](lessons-learned/cc1101-over-nrf52840-spi.md).

**This wiring can receive; the firmware does not.** The CC1101 is a
transceiver and nothing here forecloses using it as one — an incoming
packet would arrive on these same three SPI lines and raise the same
GDO0 pin, with no pad, part or trace to add. The transmitters simply
never listen ([`arrival-tracking.md`](arrival-tracking.md)), so the
option stays open at zero standing cost should that ever be revisited.

The indoor unit transmits at **reduced output power** — a metre from the
receiver, +10 dBm arrives near the top of the CC1101's usable input range
and can desensitise its front end (§19).

## The Sensor Module

One I²C bus carries whatever sensors the unit has. Outdoor units carry an
Adafruit SHT45 at 0x44; the indoor unit will carry a Waveshare BMP390 at
0x77. Firmware probes the bus at boot and reports what answers (§8), so
this wiring is identical on every unit.

No external pull-up resistors are needed. The Adafruit board carries
10 kΩ on both sides of its level shifter, and the Waveshare BMP390
provides its own.

## The Sensor Rail Switch

**The module's rail is switched, and this is not optional.** The
0.4 µW idle figure quoted for the SHT45 belongs to the Sensirion die. The
Adafruit breakout around it draws on the order of **190 µA** — some forty
times the transmitter's entire idle budget, turning a decade of shelf
life into about a year of runtime. The parts and the arithmetic are in
[`lessons-learned/breakout-boards-are-not-their-chips.md`](lessons-learned/breakout-boards-are-not-their-chips.md).

Switching the rail deletes the question rather than answering it, which
is the same move §11 makes for the e-paper module and what §8 spends a
spare pad on here. It covers the BMP390 module on the same terms — its
standby is likewise unmeasured, and would otherwise have been the
largest item in the indoor unit's budget (§16.4).

The circuit is the receiver's load switch, unchanged — a P-channel MOSFET
as a high-side switch, wired as in *Wiring Tables*.

The 100 kΩ gate pull-up is what makes it default to off. A floating gate sits at
3.3 V, Vgs = 0, switch off — so the sensor is unpowered through reset,
brownout and the whole of boot, and firmware has to ask for it. Driving
D3 LOW turns it on.

The load is well under a milliamp, so an nRF52840 GPIO could supply it
directly, the way the XIAO powers its own IMU and microphone (§3.1). The
P-FET is preferred anyway: it is the part already in the system's BOM,
and it keeps the module's ~20 µF of bulk capacitance off a pin.

**Allow the rail to settle before addressing the sensor** — the module's
regulator has to start and those capacitors have to charge. Sleep through
that wait rather than spinning: at ~6 mA awake, 10 ms per cycle is
~0.2 µA averaged, against a ~5 µA idle budget (§16.4).

## Pack Voltage Sense

A transmitter is outdoors and unattended, and §20 expects it to report
battery condition. Nothing on the board can do that on its own:
`analogReadVDD()` reads the *regulated* rail, which stays flat until the
pack is nearly gone, and the XIAO's own divider sits on the BAT charger
node, which this design leaves unconnected
(`lessons-learned/power-budget-and-onboard-telemetry.md` §6).

So the pack is divided down into D1:

``` text
pack + ----[ 4.7 MΩ ]----+----+---- D1 / AIN1
                         |    |
                  [ 4.7 MΩ ]  [ 100 nF ]
                         |    |
GND ---------------------+----+
```

A 1:2 divider puts a fresh lithium pack's ≈ 5.4 V at 2.7 V, inside the
SAADC's 3.6 V full scale at gain 1/6, and inside the pin's rating with
margin.

Two details make the high resistor values work:

- **The 100 nF is required, not decorative.** A 2.35 MΩ source is far
  above the SAADC's ~800 kΩ limit; the capacitor supplies the sampling
  charge instead, and being permanently connected it is always charged.
- **The divider is deliberately not switched.** Gating its low side with
  a GPIO would leave the tap sitting at pack voltage on a 3.3 V pin
  whenever it was off. It draws ~0.5 µA standing, ~11 % of idle — which
  costs nothing real, because §16.4 puts the transmitter's life at the
  cells' shelf life rather than at the circuit's drain.

The price of the filter is lag. The 100 nF behind 2.35 MΩ is a time
constant of about 0.24 s, so a freshly connected pack reads correctly
only after about a second, and a decision taken at boot reads the pack
as late in boot as it can. The LED's pack verdict
(`hardware-architecture.md` §19) is read after its green flash and
pause, at least 0.8 s after the pack was connected: within ~3 % of the
settled value, so only a pack already at the 3.2 V threshold can be
misjudged.

## Power

``` text
3 x AAA  ->  3.3 V buck-boost regulator  -+-> XIAO 3V3 pin (pad 12)
                                          +-> CC1101 VCC
                                          +-> P-FET source -> sensor VIN
```

All grounds are common.

**The rail enters the XIAO at the 3V3 pin, and the BAT pads stay
unconnected**, for the reasons §16.1 gives for the receiver: the on-board
BQ25101 charger drives current into the BAT node whenever USB-C is
plugged in — into non-rechargeable cells, or backwards into the
regulator's output. Measured idle by this route is 4.55 µA
(`lessons-learned/power-entry-into-the-xiao.md`).

**The regulator is the transmitter's single largest power decision.**
With no display to drive, ~80 % of the energy goes to idle, so a
high-quiescent part becomes almost the whole budget: a nanoamp-Iq
regulator gives a shelf-life-limited decade where a 35 µA part gives 3.4
years (§16.4, §16.5). Unlike the receiver, nothing here needs the rail
held at exactly 3.3 V, so the topology is free.

**Check the regulator's absolute maximum input before first power-up.**
Fresh lithium primaries sit near 1.8 V open-circuit, so a 3-cell pack can
reach ≈ 5.4 V against the 5.5 V ceiling of both candidate parts (§16.2).

USB-C goes to the XIAO's own connector: firmware and serial logs (§14).

## What Is Deliberately Not Connected

So a builder does not go looking for it:

- **No display.** The transmitter reports over the radio and shows
  nothing locally.
- **No CC1101 power gate.** There is a spare pad for one, and it is still
  not worth it: the radio sleeps at 0.2 µA on the `SPWD` strobe, so a
  gate saves nothing in normal operation, and gating it would import the
  same back-powering rules the sensor rail already brings with it (see
  *Gotchas*). The
  case it *would* cover — firmware never reaching `SPWD`, leaving the
  chip in IDLE at ~1.7 mA — is the watchdog's job (§12).
- **No buttons, no status LED.** Nothing to look at outdoors, and every
  microamp counts here more than on the receiver (§13); the XIAO's own
  LED is enough for the one indication at boot (`hardware-architecture.md`
  §19).
- **Nothing on the BAT pads** — see *Power* above.
- **No second I²C bus.** The Sense variant's IMU sits on the internal
  `Wire1` (P0.07/P0.27) and cannot collide with the sensor bus (§3.1).

## Gotchas

**`Wire.begin()` is required here.** The receiver's rule is the exact
opposite — it has no bus and calling `Wire.begin()` would corrupt two of
its signals. Do not carry that rule across when sharing code.

**Park D4/D5 low while the sensor rail is off.** An unpowered chip whose
input pins are driven feeds itself through its protection diodes, and the
switch then saves nothing. Nothing else shares this bus, so both lines
can simply be driven low — and internal pull-ups on those pads must stay
disabled, or they will do the back-powering instead.

**Port `senseChipsPowerOff()`.** The Sense variant's IMU and microphone
are powered straight from P1.08 and P1.10, and `initVariant()` leaves
both floating. Two `digitalWrite()`s at the top of `setup()` ground them
(§3.1).

**Do not cold-boot the cycle.** Every extra 100 ms of wake time per cycle
costs ~2 µA, nearly half the idle budget. Sleep in System ON with RTC
wake and keep the wake path short (§16.4, §19).

**CSN floats from reset until firmware drives it.** A 100 kΩ pull-up from
CSN to 3.3 V holds the radio deselected through that window. It costs
nothing and it is not a substitute for the `SPWD` strobe — the CC1101
sits in IDLE at ~1.7 mA after power-on however CSN is driven.

**The enclosure is unspecified, and it decides whether the readings mean
anything.** The SHT45 must see moving outside air to measure humidity at
all, and must not see rain, direct sun or standing condensation. Nothing
in this project says how.

## Open Items

Three decisions this document cannot make on its own.

**Which unit is which.** Both outdoor units are hardware-identical — same
board, same SHT45 at 0x44 — so boot-time probing cannot tell them apart,
yet each needs a distinct device ID and transmission interval, frozen
before either is sealed into its enclosure. §20 sets out the options.
One touches this document: strapping **D0** to GND on one unit, read
once at boot with the internal pull-up enabled and the pull-up then
disabled, so nothing stands. The alternatives — a compiled `DEVICEID`
table, or writing identity over USB-C — need no pad and would free D0,
so D0 stays reserved until that is settled. Assignment over the air is
not among the options: a transmitter never receives
([`arrival-tracking.md`](arrival-tracking.md)).

**Whether to wire GDO2.** The receiver wires it to tell a collision from
a genuine sync loss (§6). A transmitter has no equivalent need, since it
never listens, but carrier sense before transmitting is the mechanism a
listen-before-talk regime would require, and the 433 MHz duty-cycle
rules are still unchecked (§20). The pad costs nothing today and a
rebuild costs an opened enclosure, which is the same argument that put
GDO2 on the receiver from the start. Note that carrier sense is also
readable over SPI from `PKTSTATUS`/`RSSI` whenever the MCU is awake, so
the pad buys being *woken* by carrier, not carrier sense itself.

**Whether the built units get modified.** The rail switch and the
divider are both additions to hardware that already exists. The rail
switch is worth opening the enclosure for on its own. The divider is a
convenience.

## Where the Reasoning Lives

| Question | Section |
|---|---|
| What a transmitter is and does | `hardware-architecture.md` §19 |
| Why a transmitter never listens, and what that costs | `arrival-tracking.md` |
| Why the sensors are on the transmitters | `hardware-architecture.md` §8 |
| Why idle dominates, and what it costs | `hardware-architecture.md` §16.4 |
| Which regulator, and why it matters here | `hardware-architecture.md` §16.5 |
| Why power enters at 3V3, not BAT | `hardware-architecture.md` §16.1 |
| Why the module's rail is switched | `lessons-learned/breakout-boards-are-not-their-chips.md` |
| How to drive the CC1101 without leaking current | `lessons-learned/cc1101-over-nrf52840-spi.md` |
| What a transmitter can measure about itself | `lessons-learned/power-budget-and-onboard-telemetry.md` §6 |
| What the parts are | `devices.md` |
