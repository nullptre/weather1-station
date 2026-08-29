# Weather Station Hardware Architecture Summary

> ⚠️ **Before writing display firmware, read §11.** The e-paper module
> carries three manufacturer handling rules, two of which destroy the
> panel permanently if broken.
>
> **Open items — do not treat these as decided:**
>
> 1.  **Regulator (§16.2, §16.5).** The TPS63900 is a datasheet-based
>     recommendation, not a validated choice — availability and
>     real-world standby current are both unverified. §16.5 sets out what
>     each device actually requires and where a cheaper part is fine.
> 2.  **Power entry into the XIAO (§16.1).** BAT pad vs 3V3 pin is
>     undecided, and the BAT pad interacts with the on-board Li-ion
>     charger when USB-C is connected — which this design does routinely.
> 3.  **GPIO budget is exactly full (§12).** 11 signals, 11 pads, zero
>     spare. Freeze the assignment before assembly.
> 4.  **433 MHz duty-cycle limits (§20)** have not been checked against
>     local regulations.

## 1. Project Overview

The weather station consists of:

-   Two outdoor transmitter devices.
-   One indoor receiver/display device.
-   Sub-GHz CC1101 radios for communication between transmitters and
    receiver.
-   Environmental sensors for temperature, humidity, and atmospheric
    pressure.
-   An e-paper display on the receiver.
-   Battery-powered operation with aggressive use of sleep modes.
-   USB-C as the primary maintenance, debugging, and calibration
    interface.

A major design objective is **low power consumption**. Both transmitters
and the receiver spend most of their time asleep. The devices wake only
when measurements, radio transmission/reception, or display processing
are required.

## 2. System Architecture

The system consists of two outdoor transmitters communicating with one
indoor receiver using CC1101 sub-GHz radios.

``` text
Outdoor Transmitter 1 ---- CC1101 ----+
                                      |
                                      +---- Indoor Receiver
                                      |       - XIAO nRF52840 Sense
                                      |       - CC1101
                                      |       - BMP390 (pressure only)
                                      |       - Waveshare 4.2" e-paper
                                      |       - USB-C
                                      |
Outdoor Transmitter 2 ---- CC1101 ----+
```

The two transmitters periodically send measurements to the receiver.

The receiver does not need to listen continuously. Transmission times
should be synchronized sufficiently well that the receiver can wake
shortly before an expected transmission, enable the CC1101 receiver,
receive the packet, and return to sleep.

This is important because continuous CC1101 reception would consume
considerably more energy than MCU sleep.

## 3. Controller: Seeed Studio XIAO nRF52840 Sense

All three devices use the **Seeed Studio XIAO nRF52840 Sense**
(PlatformIO board `seeed-xiao-afruitnrf52-nrf52840-sense`, variant
`Seeed_XIAO_nRF52840_Sense`). §17 records why, against the ESP32-S3
alternative that was also considered.

Board-level standby is a few microamps — independently measured at
roughly **2.4 µA in System OFF ("deep sleep") and ~5 µA in System ON
("light sleep")**, against Seeed's "<5 µA" headline. §3.1 lists the
conditions required to actually reach those numbers. The figure
applicable to this firmware is **~3.2 µA**: System ON with full RAM
retention and the RTC running, which is what the Arduino core plus
FreeRTOS give (`lessons-learned/power-budget-and-onboard-telemetry.md`
§2).

The Cortex-M4F, native USB, SPI, I²C, GPIO interrupts and RTC wakeup
cover everything this design needs, with ample headroom for calibration
fitting, packet handling and display generation.

### 3.1 Sense Variant — Implications

The **Sense** variant is used rather than the plain XIAO nRF52840. The
differences that matter here are:

-   **GPIO count is identical.** Both boards expose the same 11 pads
    (D0--D10). The Sense adds no usable pins and costs none. The GPIO
    budget in §12 is unaffected.
-   **No I²C address conflict.** The Sense's LSM6DS3TR-C IMU sits on
    `Wire1` — internal pins P0.07 (SDA) and P0.27 (SCL) — which is a
    *separate* bus from the external `Wire` on D4/D5. It cannot collide
    with the SHT45 or BMP390.
-   **Two extra parts must be explicitly powered down for low standby:**
    the LSM6DS3TR-C IMU and the PDM microphone. Both sit behind
    firmware-controlled power pins:

    ``` text
    PIN_LSM6DS3TR_C_POWER  = 15   (P1.08)   drive LOW to cut IMU power
    PIN_PDM_PWR            = 19   (P1.10)   drive LOW to cut mic power
    ```

    With these driven low, the Sense reaches the same standby current as
    the non-Sense board. If they are left floating or high, standby
    current will be significantly higher — and **floating is the state
    the board boots into**, because `initVariant()` never touches either
    pin.

    There is no load switch: each GPIO *is* the chip's supply rail, so
    driving it low grounds the rail and the chip draws nothing. See
    `lessons-learned/power-budget-and-onboard-telemetry.md` §4 for the
    evidence and the one unconfirmed detail (`Wire1` pull-up placement).

**Conclusion: using the Sense is not a critical difference.** It costs
two extra lines of firmware and nothing else.

**Status: implemented** in the receiver firmware — `senseChipsPowerOff()`
in `firmware/rx/src/main.cpp`, called once at the top of `setup()`. Not
the sleep path: nothing turns these chips back on, so once per boot is
enough. The transmitter firmware will need the same two lines.

The following conditions are required to reach the few-microamp figures
quoted above, on either variant:

-   Put the on-board 2 MB QSPI flash (P25Q16H) into deep power-down
    (command `0xB9`), **and** leave the QSPI peripheral disabled. These
    are two separate savings worth ~17 µA and ~620 µA respectively;
    waking the flash again cannot go through the QSPI peripheral — see
    `lessons-learned/power-budget-and-onboard-telemetry.md` §3.
-   Drive the Sense IMU and microphone supply pins low (above).
-   Ensure no external peripheral is back-powered or left driving a pin
    during sleep.

The published 2.4 µA figure was taken with the board powered through the
**BAT** pad; the 3V3 route is unvalidated (§16.1). The board's own 3.3 V
LDO accounts for roughly 2.5 µA of the total and cannot be removed
without modifying the board.

The internal DC-DC regulator (`NRF_POWER->DCDCEN`) is a separate
question: it roughly halves *active* current, which matters for the
transmitter's wake path (§16.4), but does little for sleep. It requires
the DCC/DEC4 inductors to be populated — unconfirmed on this board, and
setting the bit without them makes the supply unstable.

## 4. Receiver Hardware

The receiver consists of:

-   Seeed Studio XIAO nRF52840 Sense.
-   CC1101 radio module (433 MHz).
-   Waveshare 4.2-inch e-paper display.
-   Waveshare BMP390 pressure sensor module.
-   3 × AA battery supply.
-   Appropriate 3.3 V power regulation (see §16 — this is currently an
    open item, not a solved one).
-   USB-C connection for firmware development, diagnostics, and
    calibration.

There are **no dedicated user-interface buttons** in the current design.

The receiver has **no local temperature or humidity sensor** in the
current design. Pressure is measured at the receiver because it is a
whole-locality quantity; temperature and humidity are measured at the
two outdoor sites, where they actually differ.

## 5. SPI Bus

The receiver uses SPI for:

-   CC1101 radio.
-   Waveshare e-paper display.

The SPI bus is shared. SCK and MOSI are shared by the CC1101 and
display. MISO is required by the CC1101; the e-paper display generally
does not require MISO.

Each SPI peripheral has its own chip-select signal:

``` text
nRF52840
  |
  +-- SPI SCK  ----+-- CC1101
  |                +-- e-paper
  |
  +-- SPI MOSI ----+-- CC1101
  |                +-- e-paper
  |
  +-- SPI MISO ------- CC1101
  |
  +-- GPIO ----------- CC1101 CS
  +-- GPIO ----------- e-paper CS
```

Only one SPI device is selected at a time.

Sharing the SPI bus is essential because the XIAO exposes a limited
number of GPIO pins.

## 6. CC1101 Radio

The CC1101 provides the wireless link between the outdoor transmitters
and indoor receiver.

It communicates with the nRF52840 using SPI.

Required connections are approximately:

``` text
CC1101          XIAO nRF52840

VCC      ---->  3.3 V
GND      ---->  GND
SCK      ---->  SPI SCK
MOSI     ---->  SPI MOSI
MISO     ---->  SPI MISO
CS       ---->  dedicated GPIO
GDO0     ---->  dedicated GPIO
```

The exact final GPIO assignment should be documented separately once
wiring is frozen.

The CC1101 must use **3.3 V logic and power**. Its specified supply
range is **1.8--3.6 V** — it is not 5 V tolerant on either the supply or
the SPI lines, and the common bare modules provide no level shifting.

Relevant CC1101 figures for the power budget:

``` text
RX                    ~15-17 mA   (from 3.3-3.6 V)
TX at max power       ~34 mA
SLEEP state           ~200 nA
SLEEP -> RX/TX        ~240 µs
```

The 200 nA sleep figure is low enough that not being able to power-gate
the radio (§12) is not a practical concern.

### GDO0

The GDO0 line should be retained.

It can provide an interrupt to the controller when a packet/event
occurs. Earlier designs considered sacrificing GDO0 because of GPIO
shortages, but removal of the physical buttons means this is no longer
necessary.

This gives the radio interface a conventional interrupt-driven
architecture.

## 7. Receiver Radio Scheduling

Continuous CC1101 reception should be avoided because RX current is
orders of magnitude greater than MCU sleep current.

The transmitters send measurements approximately once every five
minutes.

The intended receiver behavior is:

``` text
MCU deep sleep
CC1101 sleep
      |
      | RTC wake shortly before expected transmission
      v
Wake MCU
      |
Wake CC1101
      |
Enter RX mode
      |
Receive transmitter packet
      |
Process measurement
      |
Update display if necessary
      |
CC1101 sleep
      |
MCU deep sleep
```

The receiver should wake slightly before the expected packet to
compensate for clock drift.

The protocol can carry sequence numbers and/or timing information. This
allows the receiver to track transmitter timing and potentially minimize
the RX listening window over time.

Optimizing this listening window is likely to produce larger energy
savings than optimizing the final few microamps of MCU sleep
consumption.

## 8. I²C Environmental Sensors

The receiver has **one** local environmental sensor: the Waveshare
BMP390 (atmospheric pressure). It communicates over I²C:

``` text
nRF52840 SDA ---- BMP390
nRF52840 SCL ---- BMP390
```

The receiver has **no local temperature or humidity sensor** in the
current design — temperature and humidity come from the two outdoor
transmitters over the radio link.

I²C addresses in the system:

-   **Waveshare BMP390: 0x77** by default (changeable via a solder pad
    to 0x76) — receiver.
-   **SHT45: 0x44** — fixed, cannot be changed — transmitters only.

The Sense variant's on-board IMU sits on a separate internal I²C bus
(`Wire1`, pins P0.07/P0.27) and cannot conflict with anything on the
external bus (see §3.1).

The module should be operated at **3.3 V** so that the I²C bus remains
compatible with the nRF52840.

### Headroom for a Future Receiver-Side SHT45

The I²C bus still costs two GPIOs even with a single device on it, so
adding a receiver-side SHT45 later would consume **no additional GPIO**
and cause no address collision (0x44 vs 0x77). This is the cheapest
possible expansion path and is the reason the I²C bus is retained rather
than moving the BMP390 to SPI.

> Note: if GPIO pressure ever becomes acute, the BMP390 also supports
> SPI. Moving it to the existing SPI bus would need one CS pin while
> freeing SDA and SCL — a **net gain of one GPIO**. Doing so would
> forfeit the expansion path described above.

## 9. SHT45 (Transmitters)

The SHT45 provides temperature and relative humidity at each of the two
outdoor transmitter sites. It is **not** fitted in the receiver in the
current design.

It communicates over I²C and requires:

-   3.3 V.
-   GND.
-   SDA.
-   SCL.

Key figures: address **0x44** (fixed), supply 1.08–3.6 V, idle
consumption ≈ 0.4 µW.

No dedicated GPIO is required beyond the I²C bus.

## 10. Waveshare BMP390

The receiver uses a **Waveshare BMP390 module** for atmospheric pressure
measurement.

It is connected to the receiver device rather than the outdoor
transmitters.

For this project it should be operated in I²C mode (the module's
default), at address 0x77. It is currently the only device on the
receiver's I²C bus.

The module carries an onboard level translator and is 3.3 V / 5 V
compatible; operate it at 3.3 V. It provides its own bus pull-up
resistors, so no external pull-ups are needed.

## 11. Waveshare 4.2-inch E-Paper Display

The receiver uses a Waveshare 4.2-inch e-paper display.

The display communicates using SPI and requires additional control
signals:

-   VCC.
-   GND.
-   DIN / MOSI.
-   CLK / SCK.
-   CS.
-   DC. 
-   RST.
-   BUSY.

SPI SCK and MOSI are shared with the CC1101.

The display additionally consumes four dedicated GPIOs:

-   CS.
-   DC. 
-   RST.
-   BUSY.

BUSY is an input to the controller and indicates when the display
controller has completed an operation.

E-paper is particularly appropriate for this project because it requires
power primarily while updating. Once an image has been written, the
displayed image remains visible without continuous refresh.

The display therefore fits the receiver's long-sleep architecture very
well.

### Measured Power Figures

Waveshare specifies for this module:

-   Standby: **< 0.017 mW** (≈ 5 µA at 3.3 V).
-   Refresh: **26.4 mW typical** (≈ 8 mA at 3.3 V).
-   Full refresh ≈ 3 s, fast refresh ≈ 1--1.5 s, partial refresh
    ≈ 0.42 s.

A full refresh therefore costs roughly 8 mA × 3 s ≈ **6.7 µAh**. At one
refresh per five minutes this averages ≈ 80 µA — comparable to the radio
RX window (§18) and far larger than MCU sleep current. Refresh rate is a
first-order power decision, not a cosmetic one.

The firmware should therefore suppress refreshes that would redraw an
identical scene: a new reading that rounds to the same displayed values
buys nothing and costs 6.7 µAh. The rules below bound that optimisation
from both sides.

### Mandatory Panel-Handling Rules

These are hard constraints from the manufacturer, not preferences.
Violating them causes **permanent, unrepairable** panel damage:

-   **The panel must be put into sleep mode (or powered off) after every
    refresh.** Leaving it powered and awake holds the panel at high
    voltage and will damage the diaphragm. The firmware must issue the
    deep-sleep command at the end of every update, without exception.
-   **Minimum interval between refreshes is 180 s.** This directly
    constrains the receive schedule: with two transmitters reporting
    every 5 minutes, the receiver must **coalesce both readings into a
    single refresh**, not refresh once per received packet.
-   **The panel must be refreshed at least once every 24 hours.** The
    firmware needs a forced-refresh watchdog so a static scene cannot
    suppress updates indefinitely.
-   If partial refresh is used, a **full refresh must be performed
    periodically** to clear accumulated ghosting.
-   Note that waking from panel sleep requires a full re-initialisation,
    which is why RST must remain wired.

### Panel Supply Voltage

The panel's working voltage is **3.3 V**. Driver board revisions V2.1
and later include a level-shifting circuit and tolerate 3.3 V or 5 V
logic. This is the component with the least tolerance for a sagging
supply rail, and it is the binding constraint in §16.

## 12. GPIO Budget

The XIAO nRF52840 has relatively few exposed GPIOs, so GPIO allocation
is an important design constraint.

The receiver requires:

-   SPI SCK.
-   SPI MOSI.
-   SPI MISO.
-   E-paper CS.
-   E-paper DC.
-   E-paper RST.
-   E-paper BUSY.
-   CC1101 CS.
-   CC1101 GDO0.
-   I²C SDA.
-   I²C SCL.

That is 11 signals against exactly 11 available pads. The budget
balances, with **zero spare pins**. Concretely:

``` text
Pad   nRF52840   Fixed function      Assigned to
----  ---------  ------------------  ---------------------
D0    P0.02      GPIO/analog         (free choice)
D1    P0.03      GPIO/analog         (free choice)
D2    P0.28      GPIO/analog         (free choice)
D3    P0.29      GPIO/analog         (free choice)
D4    P0.04      I2C SDA             BMP390
D5    P0.05      I2C SCL             BMP390
D6    P1.11      UART TX             (free choice)
D7    P1.12      UART RX             (free choice)
D8    P1.13      SPI SCK             CC1101 + e-paper
D9    P1.14      SPI MISO            CC1101
D10   P1.15      SPI MOSI            CC1101 + e-paper
```

D8/D9/D10 and D4/D5 are fixed by the peripheral hardware, leaving
D0, D1, D2, D3, D6, D7 — six pads — for the six remaining control
signals (e-paper CS, DC, RST, BUSY; CC1101 CS, GDO0). It fits exactly.

Using D6/D7 as plain GPIO is safe here: the serial console runs over
native USB CDC, not hardware UART1, so nothing else needs those pins.

**Consequences of having no spare pins:**

-   There is no pin available to **power-gate** the e-paper module or
    the CC1101. Both must be shut down via their own sleep commands
    instead. This is acceptable — CC1101 sleep is 0.2 µA and e-paper
    standby ≈ 5 µA — but it removes a fallback if either part turns out
    to leak more than specified on the bench.
-   There is no pin for an external status LED, spare button, or
    debug strobe.
-   Battery voltage sensing does **not** consume a pad: it is on the
    internal P0.31 (`PIN_VBAT`) with enable on P0.14.

**If the budget needs to grow**, the drop-in escape hatch is the
**XIAO nRF52840 Sense Plus** (PlatformIO board
`seeed-xiao-afruitnrf52-nrf52840-sense-plus`), which is the same MCU and
footprint but breaks out 9 additional GPIOs on castellated SMD pads on
the underside — roughly 6 of which are usable as general GPIO. It
requires SMD-soldering the board down rather than using header pins.

That is acceptable because physical buttons have been removed.

The important optimization is bus sharing:

-   **SPI:** CC1101 + e-paper. **This is what makes the design fit.**
    Giving each device its own SCK and MOSI would require 13 pins
    against 11 available.
-   **I²C:** BMP390 only, at present. With a single device there is no
    sharing benefit today — the two pins buy a spare seat for a future
    receiver-side SHT45 at zero additional GPIO cost (see §8).

Without the shared SPI bus, the XIAO would not have enough pins.

## 13. Physical Buttons — Rejected

A five-button UI (up / down / left / right / OK) does not fit the GPIO
budget (§12) and would need an I²C PCF8574 expander to exist at all.

That works technically and is still not worth it. The receiver operates
autonomously, and user interaction is limited to infrequent calibration
and maintenance, which USB-C already serves (§14). Buttons would add a
module, wiring, enclosure complexity, firmware, failure points and
possibly standby current for no everyday benefit.

Leaving them out is also what makes the rest of the design fit: it frees
the pin that now carries the CC1101 GDO0 interrupt (§6).

## 14. USB-C Configuration and Calibration

The XIAO's USB-C connection is the maintenance interface, standing in
for the physical controls that §13 rejects: firmware flashing, serial
logs, diagnostics, and reading or editing stored calibration.

The firmware can expose a simple serial command interface, for example:

``` text
status
show-config
show-calibration
add-calibration ...
delete-calibration ...
save
reboot
```

The exact protocol can be designed later.

This keeps the autonomous battery-powered hardware minimal while still
providing a full engineering interface when one is attached. Note that
attaching it invalidates power measurements (§16).

## 15. Calibration Storage

The receiver is intended to support user-generated calibration
corrections.

Over time, approximately 20--30 calibration observations may be
collected.

Each observation can contain information such as:

-   Sensor measurement.
-   Corrected/reference value.
-   Environmental context if required.
-   Timestamp or sequence information.

This does not require a conventional database.

A small persistent structure in MCU nonvolatile storage is sufficient.

The nRF52840 has more than enough computational capability to perform
statistical fitting or interpolation over a dataset of this size.

The calibration model can therefore evolve from simple offset correction
toward a fitted correction function if measurements demonstrate that
this is useful.

## 16. Power Supply

The receiver runs from **3 × AA**; each transmitter runs from **3 × AAA
lithium primary** (or NiMH). Both need a 3.3 V rail derived from a pack
whose voltage falls steadily as it discharges.

Regulator losses matter more here than in a mains-powered design,
because every device spends nearly all of its life asleep and the
regulator is in circuit the whole time. The regulator is also the one
component whose cost differs sharply between the receiver and the
transmitters: §16.3 and §16.4 work out the two budgets, and §16.5 draws
the conclusion from them.

Complete-system sleep current should eventually be verified with a
current meter, on battery, with USB disconnected — on USB the host's
per-millisecond start-of-frame packets keep waking the CPU and the
readings are meaningless.

### 16.1 Power Entry Into the XIAO — Unresolved

The wiring concept in §22 shows "3.3 V regulator → nRF52840" without
specifying *which pin*. This matters and must be decided before
assembly:

-   **Via the BAT pad** — the on-board LDO produces the 3.3 V rail. This
    is the path used for the published 2.4 µA measurement, and the
    lowest-current option. **Hazard:** the BAT pad is wired to the
    on-board BQ25101 Li-ion charger. Connecting non-rechargeable AA
    cells (or a regulator output) here and then plugging in USB-C for
    calibration will cause the charger to drive current into that node.
    Given that USB-C is an explicit, routine part of this design (§14),
    this interaction must be resolved rather than assumed benign.
-   **Via the 3V3 pin** — back-feeds the on-board LDO's output. Commonly
    done, but it is not a specified operating mode, and reverse leakage
    through the LDO is possible.

Neither option is currently validated. This is an open hardware
question, not a settled decision.

### 16.2 What the Regulator Has To Do

Two independent requirements, and the two device types weight them very
differently.

**Requirement 1 — hold 3.3 V across the whole discharge curve.** Only
the e-paper panel actually needs a precise 3.3 V (§11). The nRF52840
(1.7 V minimum), the CC1101 (1.8 V) and the SHT45 (1.08 V) all keep
working far below any pack's end voltage. **This requirement binds on
the receiver only.**

**Requirement 2 — cost almost nothing at idle.** Every device here idles
at single-digit microamps of load, so a converter drawing tens of
microamps of its own becomes the single largest consumer in the device.
What that costs in runtime depends on how large the device's *active*
energy is — and that differs by two orders of magnitude between the
receiver and a transmitter. §16.3 and §16.4 quantify both.

**Screen on Iq, budget on efficiency.** Quiescent current is the right
spec for shortlisting: a regulator whose Iq already exceeds the sleeping
load can never be efficient at that load. But it is the wrong spec for
the budget once a nanoamp-class part is fitted, because datasheet Iq is
the converter's *no-load, not-switching* current and the part is never
in that state for long. Under a real load it runs in PFM — idling at
nanoamps while the output capacitor supplies the load, then firing a
burst of switching pulses to recharge it. What the burst cycle costs is
set by light-load **efficiency**, not by Iq.

Candidate parts:

``` text
part        topology     input range   idle cost at VIN        req. 1
---------   ----------   -----------   ---------------------   ------
TPS63900    buck-boost   1.8 - 5.5 V   nanoamp Iq, ~92% @10µA   met
TPS63802    buck-boost   1.8 - 5.5 V   11 µA Iq                 met
TLV62569    buck only    ~3.4 - 5.5 V  35 µA Iq                 FAILS
```

**Why the TLV62569 fails requirement 1.** It is step-down only and needs
about 3.4 V in for a 3.3 V out. Three alkaline AA cells run 4.5 V fresh
→ 3.4 V at roughly 60–70 % of capacity used → 3.0 V flat. Below ~3.4 V
the part goes to 100 % duty cycle and the output simply follows the
input down. That is survivable for the MCU and radio and fatal for the
display, so roughly a third of the alkaline capacity becomes unusable
for display updates. This is the more serious of its two faults; its
35 µA Iq is the lesser one.

TI lists **3S alkaline** among the TPS63900's target battery
configurations, which is exactly the receiver's pack.

**Fresh-lithium headroom.** Lithium primary cells sit near 1.8 V
open-circuit, so a fresh 3-cell transmitter pack can reach ≈ 5.4 V —
inside the 5.5 V maximum of both buck-boost candidates, but with little
margin. Verify before first power-up.

### 16.3 Receiver Power Budget

Averages for the receiver. These are **load-side** figures — current
drawn from the 3.3 V rail, downstream of the regulator:

``` text
CC1101 RX window     16 mA x 2 s per 300 s        ~107 µA   <-- largest
E-paper refresh      8 mA x 3 s per 300 s          ~80 µA   <-- second

idle   nRF52840 System ON, full RAM retention      ~3.2 µA
       P25Q16H flash in deep power-down            ~1.0 µA
       CC1101 SLEEP state                          ~0.2 µA
       BMP390 sleep                                  ~2 µA
       e-paper module standby (<0.017 mW)            ~5 µA
                                                  ---------
                                                   ~11 µA
                                                 ----------
load on the 3.3 V rail                            ~198 µA
```

The regulator's own quiescent current does **not** belong in that
column: it is drawn at VIN, on the other side of the converter, and adds
to the battery current below rather than to the rail load.

**Converting to battery current.** Load current is drawn at 3.3 V;
battery current is drawn at the pack voltage, which starts at 4.5 V and
ends at 3.0 V. Power is what is conserved, so:

``` text
I_batt = (3.3 V x I_load) / (efficiency x V_pack)  +  regulator Iq
```

At ~198 µA of load (≈ 650 µW), with a nanoamp-Iq converter:

``` text
fresh    V_pack 4.5 V    buck mode      ~160 µA from the cells
mid      V_pack 3.6 V    near unity     ~200 µA
flat     V_pack 3.0 V    boost mode     ~250 µA
```

Note the direction: with fresh cells the pack supplies **less** current
than the load draws, because the converter trades voltage for current.
Standby behaves the same way — the ~11 µA sleeping load costs about
9 µA from the cells when fresh, rising to ~15 µA when flat.

Both easy mistakes here — treating Iq as the standby cost, and summing
rail-side load with VIN-side quiescent — are written up in
`lessons-learned/power-budget-and-onboard-telemetry.md` §1.

Averaged across the discharge curve the pack supplies roughly **200 µA**
against ~2500 mAh of usable AA capacity. What the regulator's idle
current is worth, holding everything else fixed:

``` text
regulator     battery drain    runtime      cost
-----------   -------------   ---------   ---------------
nanoamp Iq         201 µA      1.42 yr    --
11 µA Iq           212 µA      1.34 yr    -5%,  -27 days
35 µA Iq           236 µA      1.21 yr    -15%, -77 days
```

**Idle is only ~6 % of the receiver's load, so the regulator is a
second-order choice here.** The RX window and the display refresh
together are ~95 % of the budget, which is the durable result and
confirms the principle in §18: shortening the RX window and suppressing
unnecessary refreshes are worth far more than microamps of standby.

That ordering holds only while the active side stays this expensive. The
2 s RX window is a placeholder that §18 argues should be ~100 ms, and
as the active side shrinks the regulator's share grows:

``` text
receiver configuration        load     nanoamp    35 µA Iq   penalty
---------------------------  -------  ---------  ----------  -------
RX 2 s,    refresh 5 min      198 µA   1.42 yr    1.21 yr     -15%
RX 100 ms, refresh 5 min       96 µA   2.91 yr    2.14 yr     -26%
RX 100 ms, refresh 15 min      43 µA   6.51 yr    3.62 yr     -44%
```

So "idle doesn't matter much" is a statement about the *current*
firmware, not about the hardware. Optimising the radio schedule promotes
the regulator up the list.

### 16.4 Transmitter Power Budget

The transmitter inverts the picture. There is no display, and one
transmission is far cheaper than one receive window — a packet costs
milliseconds where the receiver's guard window costs seconds. The
per-cycle timings below are firmware estimates, not measurements, and
the wake time in particular should be checked once the transmitter
firmware exists:

``` text
per 300 s cycle, charge drawn from the 3.3 V rail
  MCU awake              6 mA x 25 ms          150 µA·s
  SHT45 measurement      5 mA x 8.2 ms          41 µA·s
  CC1101 TX, max power  34 mA x 5 ms           170 µA·s
  CC1101 idle / PLL cal 1.7 mA x 2 ms            3 µA·s
                                             ----------
                                              ~364 µA·s  ->  ~1.2 µA avg

idle between cycles
  nRF52840 System ON, full RAM retention        ~3.2 µA
  P25Q16H flash in deep power-down              ~1.0 µA
  CC1101 SLEEP state                            ~0.2 µA
  SHT45 idle (0.4 µW)                           ~0.1 µA
                                              ---------
                                               ~4.5 µA

load on the 3.3 V rail                          ~5.7 µA   idle is ~80%
```

Against ~1200 mAh of AAA lithium primary capacity at a mid-pack 4.3 V:

``` text
regulator     battery drain    runtime    idle+Iq share of drain
-----------   -------------   ---------   ----------------------
nanoamp Iq         5.1 µA      26.6 yr             79%
11 µA Iq          16.1 µA       8.5 yr             93%
35 µA Iq          40.1 µA       3.4 yr             97%
```

**On the transmitter the regulator is essentially the entire power
budget.** A 35 µA part is seven times everything else in the device
combined and turns a pack that would otherwise outlive its own shelf
life into a 3.4-year consumable. For scale, 1 %/yr self-discharge on
that pack is only ~1.4 µA-equivalent, so with a nanoamp part the
**cells' own chemistry, not the circuit, becomes the limit** — plan on a
decade rather than the arithmetic's 26 years.

**Awake time is the other first-order variable.** At ~6 mA, every extra
100 ms of wake time per cycle costs ~2 µA — nearly half the entire idle
budget. A transmitter that cold-boots from System OFF and runs a full
Arduino init every cycle can easily spend more energy awake than asleep.
Keep the MCU in System ON with RTC wake, and keep the wake path short.

### 16.5 Regulator Choice, Per Device

**The TPS63900 is the recommended part, not a hard requirement.** What
each device actually needs:

-   **Receiver.** Requirement 1 is binding — a buck-boost (or another
    topology that holds 3.3 V down to 3.0 V input) is mandatory, because
    the e-paper panel is the least tolerant component of a sagging rail.
    Requirement 2 is second-order here: even a 35 µA part costs only
    ~15 % of runtime. So the **TPS63802 is a perfectly acceptable
    substitute** — its 11 µA costs ~27 days out of a 1.4-year pack, and
    it solves the requirement that actually matters. The TLV62569 is
    excluded on requirement 1 alone.
-   **Transmitters.** Requirement 1 does not apply — nothing in a
    transmitter cares about a sagging rail. Requirement 2 is close to
    the whole decision: ~3.4 years with a 35 µA part against a
    shelf-life-limited decade with a nanoamp one. **This is where the
    TPS63900 earns its price**, and where a high-Iq part should be
    refused.

Fitting the same TPS63900 in all three units is the simplest answer and
the current plan (`devices.md`), but a mixed BOM is legitimate: if only
one low-Iq part can be sourced, it belongs in the transmitters.

Worth evaluating for the transmitters specifically: their only reason to
carry a regulator at all is to cap the fresh pack's ≈ 5.4 V against the
nRF52840's 3.6 V absolute maximum. A cell count or supply topology that
stays inside 1.8–3.6 V without conversion removes the regulator — and
therefore its entire idle cost — from the dominant term of the
transmitter budget. Not yet analysed; the cell chemistry and its
end-of-life voltage decide whether it is viable.

## 17. Why nRF52840 Instead of ESP32-S3

An ESP32-S3 was considered because larger ESP32-S3 development boards
expose many more GPIO pins.

**The GPIO objection turns out to be weak.** The XIAO ESP32-S3 Plus
exposes 9 additional GPIOs on castellated SMD pads underneath (23 pins
total: 11 through-hole, 9 castellations, 3 power). Using them requires
surface-mounting the board to a carrier PCB rather than socketing it,
but needs no mating board-to-board connector. (The fine-pitch B2B
connector belongs to the ESP32-S3 *Sense*, where it carries the camera
module.) The same castellated arrangement exists on the **XIAO nRF52840
Sense Plus**, which is the relevant escape hatch here (§12).

A larger ESP32-S3 DevKit would also solve the GPIO problem, but
development boards carry permanently powered circuitry — power LEDs,
USB-to-UART bridges, RGB LEDs, regulators with nontrivial Iq — so
board-level deep-sleep consumption is often far worse than the chip's
own specification.

**The decision therefore rests on standby current alone.** The XIAO
ESP32-S3 family is itself well optimised at ~14 µA deep sleep; the XIAO
nRF52840 reaches ~2.4 µA. Wi-Fi is not required, so nothing offsets the
~12 µA difference.

What that ~12 µA is worth differs sharply by device, for exactly the
reason the regulator choice does (§16.5):

-   **Receiver** — ~12 µA against a ~198 µA load is ~6 %. Real, but far
    smaller than the RX window (~107 µA) or the display refresh
    (~80 µA). Standby current is not what decides the receiver's battery
    life, and this section should not be treated as load-bearing for it.
-   **Transmitter** — ~12 µA is roughly **three times the transmitter's
    entire 5.7 µA load** (§16.4). It would take pack drain from ~5 µA to
    ~15 µA, moving the device back from shelf-life-limited to
    consumption-limited. Here the choice is decisive.

Therefore the **Seeed Studio XIAO nRF52840 Sense is used in all three
devices**. It is also cheaper and simpler and has no drawback for this
application, so the choice would stand even if the standby advantage
were worth less than it is.

## 18. Important Power-Management Principle

The MCU is not necessarily the dominant power consumer.

The CC1101 draws roughly **15--17 mA while receiving** from a 3.3 V
supply (and ~34 mA transmitting at maximum output power), whereas the
nRF52840 can sleep at ~2.4 µA. That is a ratio of about 6000:1 — nearly
four orders of magnitude.

Therefore:

> Minimizing CC1101 receive time is more important than optimizing a few
> additional microamps of MCU sleep current.

The receiver and transmitters should consequently maintain reasonably
synchronized schedules.

For a nominal five-minute transmission interval, a conceptual schedule
is:

``` text
T+0 s       transmitter sends
...
T+298 s     receiver wakes
T+299 s     CC1101 enters RX
T+300 s     expected next packet
T+300.x s   packet received
T+301 s     radio and MCU return to sleep
```

The actual guard interval should be determined experimentally based on
oscillator drift and synchronization behavior.

### Drift Budget — The 2 s Guard Is Generous

The XIAO nRF52840 Sense carries a real **32.768 kHz crystal** (the
Arduino variant is built with `USE_LFXO`, not `USE_LFRC`), so the
low-frequency clock is crystal-disciplined rather than RC-based. This
matters: a calibrated internal RC would drift by seconds over a
five-minute interval and would break the schedule below.

With a typical ±20 ppm tuning-fork crystal at both ends, worst-case
relative drift over a 300 s interval is:

``` text
300 s x 40 ppm  =  12 ms
```

Outdoor temperature makes this worse but not dramatically. Tuning-fork
crystals have a parabolic temperature coefficient of about
-0.035 ppm/°C² around a +25 °C turnover, so a transmitter at -20 °C
runs roughly 71 ppm slow:

``` text
300 s x ~91 ppm  =  ~27 ms worst case
```

Against this, the 1--2 s guard interval sketched above is **two orders
of magnitude larger than necessary** — and since RX time is the single
largest consumer in the budget (§16.3), that margin is expensive. A
guard of ~100 ms is defensible once drift is characterised on the bench,
which would cut the RX contribution from ~107 µA to well under 20 µA.

Two caveats before shrinking the window:

-   **Initial acquisition is a separate problem.** On first boot, or
    after losing sync, the receiver has no idea when the transmitter
    will speak and must listen across a full interval. The firmware
    needs an explicit acquisition mode distinct from the tracking mode
    described here.
-   **CC1101 Wake-on-Radio (WOR) is not mentioned in this design.** The
    chip can duty-cycle its own receiver in hardware and raise GDO0 only
    on a valid preamble, without waking the MCU at all. Given that GDO0
    is already wired, this is worth evaluating as an alternative to
    tight MCU-side scheduling — it degrades far more gracefully when
    sync is lost.

CC1101 startup from SLEEP to RX is ~240 µs, which is negligible against
any of these intervals.

## 19. Transmitter Devices

There are two transmitter devices.

Each transmitter contains:

-   Seeed Studio XIAO nRF52840 Sense.
-   CC1101 radio.
-   SHT45 temperature/humidity sensor over I²C.
-   Battery power supply (3 × AAA lithium primary or NiMH per
    `devices.md`).

The transmitters operate periodically rather than continuously.

Typical cycle:

``` text
sleep
  |
RTC wake
  |
read sensor
  |
wake CC1101
  |
transmit packet
  |
CC1101 sleep
  |
MCU sleep
```

**A transmitter is idle-dominated, unlike the receiver.** One
transmission costs milliseconds where the receiver's guard window costs
seconds, so ~80 % of a transmitter's energy is spent doing nothing at
all (§16.4). Two consequences shape the firmware and the BOM: the
regulator's quiescent current is the single largest term in the budget
(§16.5), and the cycle must not cold-boot — every extra 100 ms of wake
time per cycle costs ~2 µA, nearly half the entire idle budget. Sleep in
System ON with RTC wake, and keep the wake path short.

Each transmitter should have a unique device ID so the receiver can
distinguish its packets.

The two transmitters should ideally use scheduled transmission slots
rather than transmitting simultaneously.

For example:

``` text
T+0.0 s    Transmitter 1
T+1.0 s    Transmitter 2
```

The exact spacing can be determined later.

## 20. Radio Protocol Considerations

The custom packet protocol should eventually include at least:

-   Protocol/version identifier.
-   Transmitter ID.
-   Packet sequence number.
-   Sensor measurements.
-   Battery information.
-   Error/integrity protection.

The CC1101 already provides useful packet-handling features, but the
application protocol should still make packets unambiguous and
versionable.

A monotonically increasing sequence number is particularly useful
because the receiver can detect:

-   Missed packets.
-   Duplicate packets.
-   Transmitter resets.
-   Communication reliability.

Battery voltage/status should also be transmitted so the receiver can
display or log remote battery condition.

### Regulatory — Not Yet Checked

The system operates at **433 MHz**. Depending on region, the 433 MHz ISM
band carries **duty-cycle restrictions** on transmit time. A five-minute
reporting interval with short packets is almost certainly compliant, but
**this has not been verified against local regulations** and should be
before the design is finalised. It also argues against any future
"transmit more often" change being made casually.

## 21. Development Environment

Development is performed on macOS using VS Code and PlatformIO.

The project can maintain separate transmitter and receiver firmware:

``` text
weather-station/
├── rx/
├── tx/
└── ...
```

Alternatively, a common PlatformIO project can define multiple
environments if sharing code becomes important.

Shared code is likely to become useful for:

-   CC1101 configuration.
-   Packet definitions.
-   Serialization.
-   CRC/error handling.
-   Sensor abstractions.
-   Timing constants.
-   Device identifiers.

A future project layout should therefore consider a common library
shared by `rx` and `tx`.

## 22. Current Receiver Wiring Concept

``` text
                    3 × AA
                       |
                3.3 V regulator
                       |
          +------------+-------------+
          |            |             |
          v            v             v
       nRF52840      CC1101       peripherals
          |
          +---- SPI SCK  -------- CC1101
          |                    \-- e-paper
          |
          +---- SPI MOSI -------- CC1101
          |                    \-- e-paper
          |
          +---- SPI MISO -------- CC1101
          |
          +---- GPIO ------------ CC1101 CS
          +---- GPIO ------------ CC1101 GDO0
          |
          +---- GPIO ------------ e-paper CS
          +---- GPIO ------------ e-paper DC
          +---- GPIO ------------ e-paper RST
          +---- GPIO <----------- e-paper BUSY
          |
          +---- I²C SDA ---------- BMP390
          |                        (spare seat for a future SHT45)
          +---- I²C SCL ---------- BMP390
          |
          +---- USB-C ------------ development
                                   calibration
                                   diagnostics
```

## 23. Current Design Decision

The current receiver architecture is:

-   **Controller:** Seeed Studio XIAO nRF52840 Sense.
-   **Radio:** CC1101 over shared SPI, including GDO0 interrupt.
-   **Display:** Waveshare 4.2-inch e-paper over shared SPI, with the
    mandatory sleep/180 s/24 h handling rules of §11.
-   **Pressure:** Waveshare BMP390 module over I²C (0x77).
-   **Temperature/humidity:** none at the receiver — supplied by the two
    transmitters over the radio link. The I²C bus can accept a local
    SHT45 later at no GPIO cost (§8).
-   **User interface:** No physical buttons.
-   **Configuration/calibration:** USB-C.
-   **Power:** 3 × AA batteries through a wide-input buck-boost
    regulator. Buck-boost is **mandatory** here because the panel cannot
    take a sagging rail; low quiescent current is merely desirable, so
    the **TPS63900** is preferred and the **TPS63802** is acceptable at
    roughly 5 % of runtime (§16.5). Availability is unconfirmed and the
    power-entry pin on the XIAO is still undecided (§16.1).
-   **Operating strategy:** Deep sleep for the majority of the time,
    with scheduled wakeup around synchronized transmitter slots.
    Shortening the RX window is the largest available saving (§18).

Each transmitter is the same controller and radio plus an SHT45, on
3 × AAA lithium primary. Its priorities are inverted: no display, so no
rail-voltage constraint, and ~80 % of its energy goes to idle — which
makes a **nanoamp-Iq regulator** and a short wake path the two decisions
that matter (§16.4, §16.5).

The architecture prioritizes **low standby consumption, minimal hardware
complexity, long battery life, and reliable scheduled radio operation**
over always-available physical controls or Wi-Fi connectivity.
