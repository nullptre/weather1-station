# Weather Station Hardware Architecture Summary

> **Verification status (2026-08-29).** This document has been checked
> against vendor datasheets and the installed board-support package. The
> overall architecture, component selection, bus sharing, GPIO budget,
> and power-management reasoning all hold up. Corrections and additions
> have been folded into the sections below.
>
> **Unresolved items — do not treat these as decided:**
>
> 1.  **Regulator choice (§16.2).** The TLV62569 was disqualified
>     (35 µA Iq; cannot hold 3.3 V below ~3.4 V input). `devices.md` now
>     specifies the **TPS63900** buck-boost (1.8–5.5 V in, ≈ 92 %
>     efficient at a 10 µA load). This is a datasheet-based
>     recommendation — **availability and real-world standby current are
>     not yet verified.**
> 2.  **Power entry into the XIAO (§16.1).** BAT pad vs 3V3 pin is
>     undecided, and the BAT pad interacts with the on-board Li-ion
>     charger when USB-C is connected — which this design does routinely.
> 3.  ~~Receiver SHT45.~~ **Resolved.** The receiver has **no**
>     temperature/humidity sensor and the transmitters have **no**
>     pressure sensor. May change later — see §8.
> 4.  **E-paper handling rules (§11).** Three manufacturer constraints
>     were previously absent and two of them can permanently destroy the
>     panel. Firmware must honour them.
> 5.  **GPIO budget is exactly full (§12).** 11 signals, 11 pads, zero
>     spare. Freeze the assignment before assembly.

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

The receiver initially included physical UI buttons. These were
ultimately removed from the design because calibration and configuration
are infrequent and can instead be performed through USB-C. This
substantially simplifies the GPIO requirements and allows the low-power
Seeed Studio XIAO nRF52840 Sense to remain the controller for the
receiver.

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

The selected controller for the receiver is the **Seeed Studio XIAO
nRF52840 Sense** (PlatformIO board
`seeed-xiao-afruitnrf52-nrf52840-sense`, variant
`Seeed_XIAO_nRF52840_Sense`).

An ESP32-S3 was considered, including the XIAO ESP32-S3 Plus and larger
ESP32-S3 development boards. The nRF52840 was ultimately selected
primarily because of **lower sleep power consumption**.

The XIAO nRF52840 can achieve board-level standby consumption of only a
few microamps with an appropriately configured low-power setup —
independently measured at roughly **2.4 µA in System OFF ("deep sleep")
and ~5 µA in System ON ("light sleep")**. See §3.1 for the conditions
required to actually reach those numbers. Seeed's own headline figure is
"<5 µA". The XIAO ESP32-S3 family is approximately 14 µA-class in deep
sleep by comparison.

The nRF52840 also provides:

-   ARM Cortex-M4F MCU.
-   BLE support.
-   Native USB.
-   SPI.
-   I²C.
-   GPIO interrupts.
-   RTC/timer-based wakeup.
-   Very good low-power operating modes.
-   Sufficient processing capability for filtering, calibration
    calculations, packet handling, and display generation.

Wi-Fi is not required for the current weather-station architecture, so
the ESP32-S3's Wi-Fi capability does not justify its higher standby
consumption.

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
    (command `0xB9`). This is the single largest contributor if omitted.
    Waking it again cannot go through the QSPI peripheral — see
    lessons-learned/power-budget-and-onboard-telemetry.md §3c.
-   Enable the internal DC-DC regulator (`NRF_POWER->DCDCEN = 1`).
-   Power the board through the **BAT** pad, not the 3V3 pin
    (see §16.1).
-   Ensure no external peripheral is back-powered or left driving a pin
    during sleep.

The board's own 3.3 V LDO accounts for roughly 2.5 µA of the total and
cannot be removed without modifying the board.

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
-   **The panel must be refreshed at least once every 24 hours.** This
    bounds the "skip the refresh if nothing changed" optimisation in
    §22 — the firmware needs a forced-refresh watchdog so a static scene
    cannot suppress updates indefinitely.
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

## 13. Physical Buttons --- Removed

An earlier design included approximately five receiver buttons:

-   UP.
-   DOWN.
-   LEFT.
-   RIGHT.
-   OK.

Because the XIAO does not have enough GPIOs for all receiver peripherals
plus these buttons, an I²C PCF8574 GPIO expander was considered.

This would work technically, but it was decided that physical buttons
are unnecessary.

The receiver normally operates autonomously, and user interaction is
expected primarily for infrequent calibration and maintenance.

Adding buttons would introduce:

-   Additional PCB/module.
-   Additional wiring.
-   Additional enclosure complexity.
-   Additional firmware.
-   Possible additional standby current.
-   More failure points.
-   GPIO pressure.

without providing significant everyday benefit.

The PCF8574 and physical buttons are consequently **not part of the
current design**.

## 14. USB-C Configuration and Calibration

The XIAO's USB-C connection will serve as the maintenance interface.

When calibration or configuration is required, the receiver can be
connected to a computer.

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

USB can also be used for:

-   Firmware flashing.
-   Debugging.
-   Serial logs.
-   Diagnostics.
-   Reading stored measurements.
-   Calibration management.
-   Configuration changes.
-   Development and testing.

This keeps the autonomous battery-powered hardware minimal while still
providing a powerful engineering interface when necessary.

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

The receiver is intended to operate from **3 × AA batteries**.

The battery voltage must be converted to the 3.3 V rail required by the
electronics.

Regulator losses matter more here than in a mains-powered design,
because the receiver spends most of its lifetime sleeping and the
regulator is in circuit the whole time.

Two distinct things need considering, and §16.3 keeps them apart: the
regulator's own quiescent current, and its **conversion efficiency at
the very light loads this system actually presents**. Quiescent current
is a useful screening spec when shortlisting parts — a regulator whose
Iq is already several times the sleeping load can never be efficient at
that load. But once a nanoamp-class part is chosen, Iq drops out of the
arithmetic entirely and efficiency at the real load is what determines
battery life.

The complete standby current includes:

-   MCU.
-   Voltage regulator.
-   CC1101 sleep current.
-   Sensor sleep currents.
-   E-paper board leakage.
-   Pull-up resistors.
-   LEDs, if any.
-   Other board-level leakage.

The complete-system sleep current should eventually be verified
experimentally with a current meter.

Power measurements should be made with USB disconnected and the receiver
powered exactly as it will be during normal battery operation.

### 16.1 Power Entry Into the XIAO — Unresolved

The wiring concept in §23 shows "3.3 V regulator → nRF52840" without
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

### 16.2 Regulator Selection

The **TLV62569** 3.3 V buck module is not suitable for this design. Two
independent problems rule it out:

**Problem 1 — quiescent current dominates the entire power budget.**
The TLV62569's quiescent current is **35 µA typical**. Against an MCU
that sleeps at 2.4 µA, the regulator alone would draw more than ten
times the rest of the sleeping system combined:

``` text
nRF52840 Sense, System OFF, flash powered down    ~2.4 µA
CC1101 SLEEP state                                 ~0.2 µA
BMP390 sleep                                       ~2 µA
E-paper module standby (<0.017 mW)                 ~5 µA
                                                  --------
subtotal                                          ~10 µA
TLV62569 quiescent current                        ~35 µA   <-- dominates
                                                  --------
total standby                                     ~45 µA
```

This does not invalidate the choice of the nRF52840 — but it does mean
that **selecting the nRF52840 for its 2.4 µA sleep current and then
pairing it with a 35 µA regulator discards most of the benefit.** The
reasoning in §17 is sound; the parts list does not yet honour it.

**Problem 2 — a buck converter cannot hold 3.3 V from 3 × AA.**
The TLV62569 is step-down only, with a stated usable input range of
about 3.4--5.5 V for a 3.3 V output. Three alkaline AA cells run:

``` text
4.5 V fresh  ->  3.4 V at roughly 60-70% of capacity used  ->  3.0 V flat
```

Below ~3.4 V the part enters 100% duty cycle and the output simply
follows the input downward. The MCU (min 1.7 V) and CC1101 (min 1.8 V)
both tolerate this. **The e-paper panel does not** — it wants 3.3 V, and
is the first thing that will misbehave. The practical effect is that a
large fraction of the alkaline capacity is unusable for display updates.

**Resolution — TPS63900.** `devices.md` specifies the **TPS63900**
buck-boost converter instead:

``` text
Input range        1.8 - 5.5 V      covers 4.5 V fresh -> 3.0 V flat
Efficiency         ~92% at 10 µA    the figure that governs standby
Output current     up to 400 mA     vs ~50 mA peak demand
```

TI explicitly lists **3S alkaline** among the target battery
configurations for this part, which is exactly this design. It fixes
both problems at once: it holds 3.3 V across the entire discharge curve,
and at a 10 µA load it converts at ~92 % rather than burning a fixed
35 µA regardless of what the load is doing.

**Why efficiency and not quiescent current.** The TPS63900's datasheet
Iq is nanoamp-class, but that figure does not describe this system: it
is the converter's *no-load, not-switching* current. Under a real ~10 µA
load the part runs in PFM — it idles at nanoamps while the output
capacitor supplies the load, then fires a short burst of switching
pulses to recharge it, then idles again. It is never in the no-load
state for long, so what the burst cycle costs is set by light-load
efficiency. Iq is worth checking when shortlisting parts, and worth
nothing in the budget once a nanoamp-class part is fitted.

Two caveats carried over from `devices.md`:

-   The TPS63900 is not commonly sold as a hobbyist breakout the way the
    TLV62569 is. Availability should be confirmed before committing. The
    fallback is the **TPS63802** (11 µA Iq) — worse on standby, but it
    still solves the voltage-range problem, which is the more serious of
    the two faults.
-   Fresh lithium primary cells sit near 1.8 V open-circuit, so a fresh
    3-cell transmitter pack can reach ≈ 5.4 V — inside the TPS63900's
    5.5 V maximum, but with little margin. Verify before first power-up.

### 16.3 Indicative Power Budget

Rough averages for the receiver, to establish which optimisations
actually matter. These are **load-side** figures — current drawn from
the 3.3 V rail, downstream of the regulator:

``` text
CC1101 RX window   16 mA x 2 s per 300 s      ~107 µA   <-- largest
E-paper refresh    8 mA x 3 s per 300 s        ~80 µA   <-- second
Everything else asleep                         ~10 µA
                                              ---------
load on the 3.3 V rail                        ~197 µA
```

**Converting to battery current.** The figure above is not what the
cells see, and the difference is not a rounding error. Load current is
drawn at 3.3 V; battery current is drawn at the pack voltage, which
starts at 4.5 V and ends at 3.0 V. Power is what is conserved, so:

``` text
I_batt = (3.3 V x I_load) / (efficiency x V_pack)
```

At ~197 µA of load (≈ 650 µW) and ~90 % blended efficiency:

``` text
fresh    V_pack 4.5 V    buck mode      ~160 µA from the cells
mid      V_pack 3.6 V    near unity     ~200 µA
flat     V_pack 3.0 V    boost mode     ~240 µA
```

Boost-mode efficiency is typically a few points below buck, so treat
~250 µA as the realistic end-of-life figure rather than 240.

Note the direction: with fresh cells the pack supplies **less** current
than the load draws, because the converter trades voltage for current.
Standby behaves the same way — the ~10 µA sleeping load costs about
8 µA from the cells when fresh, rising to about 13 µA when flat.

Both easy mistakes here — treating Iq as the standby cost, and summing
rail-side load with VIN-side quiescent — are written up in
`lessons-learned/power-budget-and-onboard-telemetry.md` §1.

Averaged across the discharge curve the pack supplies roughly **200 µA**.
Against ~2500 mAh of usable AA capacity that is about **12 500 hours, or
~1.4 years** of operation.

For comparison, the TLV62569 would have added its fixed 35 µA on top of
the same conversion loss — roughly 235 µA at mid-discharge against
200 µA. The swap is worth about 15 % of total system consumption for
zero design complexity. (It would also have stopped regulating entirely
below ~3.4 V, which remains the more serious of its two faults.)

The ordering is the durable result and it does not change: the RX window
and the display refresh together are ~95 % of the budget. This confirms
the principle stated in §18 — shortening the RX window and suppressing
unnecessary display refreshes are worth far more than the last few
microamps of MCU sleep current, or any further regulator shopping.

## 17. Why nRF52840 Was Selected Instead of ESP32-S3

An ESP32-S3 was considered because larger ESP32-S3 development boards
expose many GPIO pins.

The XIAO ESP32-S3 Plus was also investigated. It exposes **9 additional
GPIOs on castellated SMD pads on the underside of the board** (23 pins
total: 11 through-hole GPIO, 9 SMD castellations, 3 power). Using them
requires surface-mounting the board to a carrier PCB rather than using
header pins, but it does **not** require a mating board-to-board
connector.

(The fine-pitch B2B expansion connector belongs to the XIAO ESP32-S3
**Sense**, where it carries the camera module — not to the Plus.)
The GPIO-access objection to the Plus is therefore weak, and the
decision against the ESP32-S3 rests on standby current alone.

The same castellated-pad arrangement exists on the **XIAO nRF52840
Plus / Sense Plus**, which is the more relevant option here (see §12).

A larger ESP32-S3 DevKit solves the GPIO problem but introduces another
concern: development boards frequently contain permanently powered
circuitry such as:

-   Power LEDs.
-   USB-to-UART bridges.
-   Regulators with nontrivial quiescent current.
-   RGB LEDs.
-   Other support circuitry.

Consequently, board-level deep-sleep consumption can be substantially
higher than the ESP32-S3 chip's own deep-sleep specification.

The XIAO ESP32-S3 family itself is much better optimized and has
approximately 14 µA-class deep-sleep consumption.

However, the **XIAO nRF52840 can achieve only a few microamps of standby
current** (~2.4 µA measured, versus ~14 µA for the ESP32-S3 class) — an
advantage of roughly 12 µA.

Because Wi-Fi is not required and the receiver spends most of its
operating lifetime asleep, standby efficiency was chosen as the deciding
factor.

Therefore, **Seeed Studio XIAO nRF52840 Sense is the selected receiver
controller**.

> **Caveat on this reasoning.** The ~12 µA advantage being optimised for
> here was smaller than the ~35 µA the originally-specified regulator
> wasted (§16.2), and is far smaller than the ~107 µA spent in the RX
> window (§16.3). The nRF52840 is still the right choice — it is
> cheaper, simpler, and has no downside for this application given that
> Wi-Fi is unnecessary — but standby current alone is a thinner
> justification than this section implies. The decision should not be
> treated as load-bearing for battery life until §16.2 is resolved.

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

## 22. Key Engineering Constraints

### GPIO Count

The XIAO nRF52840 has enough GPIOs for the current receiver architecture
only because SPI and I²C are shared and physical buttons were
eliminated.

GPIO allocation should therefore be frozen and documented before final
assembly.

### Power Consumption

The entire system is battery powered.

Low-power design must include peripherals and regulators, not only MCU
sleep modes.

### Radio Synchronization

Keeping the CC1101 continuously in RX would severely reduce battery
life.

The receiver must wake around expected transmitter slots.

### Clock Drift

Independent transmitter and receiver clocks will drift.

The listening window needs sufficient guard time, or the firmware needs
a synchronization/drift-correction strategy.

Both ends run a 32.768 kHz crystal, so the drift is small — on the order
of tens of milliseconds over a five-minute interval even with outdoor
temperature swings. See §18 for the worked budget. The real constraint
is not steady-state drift but **initial acquisition** after boot or
after sync is lost.

### E-Paper Update Energy

E-paper consumes little energy while displaying a static image but
considerably more during refresh.

The receiver should therefore avoid unnecessary refreshes. For example,
the display does not necessarily need to refresh if a newly received
value would produce exactly the same displayed result.

This optimisation is bounded on both sides by the panel's own rules
(§11): refreshes must be **at least 180 s apart**, and the panel must be
refreshed **at least once every 24 hours** regardless of whether
anything changed. A forced-refresh timer is required.

### Battery Voltage

Three AA cells do not provide a constant voltage throughout their
discharge cycle.

The regulator must operate correctly across the complete expected
battery-voltage range.

### Debugging Versus Battery Operation

USB connection changes the power environment.

Power-consumption measurements should therefore be performed with USB
disconnected and with the receiver powered exactly as it will be in
normal operation.

## 23. Current Receiver Wiring Concept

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

## 24. Current Design Decision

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
-   **Power:** 3 × AA batteries through a **TPS63900** wide-input
    buck-boost regulator (§16.2). Availability is unconfirmed and the
    power-entry pin on the XIAO is still undecided (§16.1).
-   **Operating strategy:** Deep sleep for the majority of the time,
    with scheduled wakeup around synchronized transmitter slots.

The architecture prioritizes **low standby consumption, minimal hardware
complexity, long battery life, and reliable scheduled radio operation**
over always-available physical controls or Wi-Fi connectivity.
