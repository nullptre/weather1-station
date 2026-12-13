# Weather Station Hardware Architecture Summary

> ⚠️ **Before writing display firmware, read §11.** The e-paper module
> carries three manufacturer handling rules, two of which destroy the
> panel permanently if broken.
>
> **What is being built:** two outdoor transmitters and the receiver.
> The indoor transmitter that carries the barometer (§19) is specified
> here and **not implemented** — so the system has no pressure reading
> until it exists. Its device ID is reserved now, because changing it
> later means reflashing every unit (§20).
>
> **Open items — do not treat these as decided:**
>
> 1.  **Regulator (§16.2, §16.5).** The TPS63900 is a datasheet-based
>     recommendation, not a validated choice — availability and
>     real-world standby current are both unverified. §16.5 sets out what
>     each device actually requires and where a cheaper part is fine.
> 2.  **GPIO budget has one spare pad (§12).** 10 signals into 11 pads.
>     The pin-level assignment lives in
>     [`receiver-wiring.md`](receiver-wiring.md); a second new signal
>     means giving one up, or moving to the Sense Plus. The transmitters
>     have room and their map is in
>     [`transmitter-wiring.md`](transmitter-wiring.md).
> 3.  **433 MHz duty-cycle limits (§20)** have not been checked against
>     local regulations.
> 4.  **Nothing yet tells one outdoor transmitter from the other (§20).**
>     They are hardware-identical, so boot-time probing cannot assign a
>     device ID, and a transmitter never receives
>     ([`arrival-tracking.md`](arrival-tracking.md)) so nothing can be
>     assigned over the air either. Until it is resolved every
>     transmitter sends unit ID 0, which is enough while there is no
>     receiver; resolving it means reflashing every transmitter.

## 1. Project Overview

The weather station consists of:

-   Two outdoor transmitter devices.
-   One indoor receiver/display device.
-   One indoor transmitter carrying the barometer — **planned, not
    built** (§19).
-   Sub-GHz CC1101 radios for communication between transmitters and
    receiver.
-   Environmental sensors for temperature, humidity, and atmospheric
    pressure.
-   An e-paper display on the receiver.
-   Battery-powered operation with aggressive use of sleep modes.
-   USB-C as the primary maintenance, debugging, and calibration
    interface.

**All sensing happens at the transmitters.** The receiver is a pure
radio-and-display node and carries no sensor of its own. Until the
indoor transmitter is built, the system measures temperature and
humidity only — **there is no pressure reading**.

A major design objective is **low power consumption**. Both transmitters
and the receiver spend most of their time asleep. The devices wake only
when measurements, radio transmission/reception, or display processing
are required.

## 2. System Architecture

The system consists of transmitters communicating with one indoor
receiver using CC1101 sub-GHz radios.

``` text
Outdoor Transmitter 1 ---- CC1101 ----+
  - SHT45 (temp/humidity)             |
                                      +---- Indoor Receiver
Outdoor Transmitter 2 ---- CC1101 ----+       - XIAO nRF52840 Sense
  - SHT45 (temp/humidity)             |       - CC1101
                                      |       - Waveshare 4.2" e-paper
Indoor Transmitter    ---- CC1101 ----+       - USB-C
  - BMP390 (pressure)                         no sensors
  PLANNED, NOT BUILT (§19)
```

The transmitters periodically send measurements to the receiver.

Two outdoor transmitters are built. The indoor transmitter is a
documented plan: the receiver enables it with a compile-time switch and
carries no runtime logic for its absence (§19).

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
conditions required to actually reach those numbers. This firmware runs
System ON with full RAM retention and the RTC going — what the Arduino
core plus FreeRTOS give
(`lessons-learned/power-budget-and-onboard-telemetry.md` §2) — for which
the chip's own figure is **~3.2 µA**. The whole board in that state,
powered the way this design powers it, **measures 4.55 µA** (§16.1).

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
    *separate* bus from the external `Wire` on D4/D5. On a transmitter it
    cannot collide with the SHT45 or BMP390; the receiver has no external
    I²C bus at all (§12).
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
in `firmware/shared/sense.cpp`, called once at the top of `setup()`. Not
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

The published 2.4 µA figure is System OFF through the **BAT** pad. This
design powers the board at the **3V3 pin** instead (§16.1), which leaves
the on-board LDO's input unpowered so that only leakage through it
counts. Measured that way, with this firmware's System ON state and full
RAM retention: **4.55 µA**, against 4.16 µA of datasheet parts
(`lessons-learned/power-entry-into-the-xiao.md`).

The internal DC-DC regulator (`NRF_POWER->DCDCEN`) is a separate
question: it roughly halves *active* current, which matters for the
transmitter's wake path (§16.4), but does little for sleep. It requires
the DCC/DEC4 inductors to be populated — unconfirmed on this board, and
setting the bit without them makes the supply unstable.

## 4. Receiver Hardware

The receiver consists of:

-   Seeed Studio XIAO nRF52840 Sense.
-   CC1101 radio module (433 MHz), with **both GDO0 and GDO2** wired
    (§6).
-   Waveshare 4.2-inch e-paper display on the permanent 3.3 V rail, with
    a pull-down on RST (§11).
-   3 × AA battery supply.
-   Appropriate 3.3 V power regulation (see §16 — this is currently an
    open item, not a solved one).
-   USB-C connection for firmware development, diagnostics, and
    calibration.

There are **no dedicated user-interface buttons** in the current design.

**The receiver carries no sensor.** Every measurement arrives over the
radio link. Temperature and humidity differ between the two outdoor
sites and are measured there; pressure is a whole-locality quantity and
is measured once, at the indoor transmitter (§10, §19).

Keeping the receiver sensor-free is what frees the two I²C pads: one
carries the e-paper's DC line, and the other is the GPIO budget's only
spare (§12).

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
GDO2     ---->  dedicated GPIO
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

### GDO0 and GDO2

The CC1101 exposes three general digital outputs. GDO1 is unusable here
— it is multiplexed onto the SPI MISO pin. GDO0 and GDO2 are both wired
to dedicated GPIOs on the receiver, each configured through its `IOCFGx`
register to report a different event.

**GDO0 — packet events.** Asserted on sync word / packet received. This
gives the radio interface a conventional interrupt-driven architecture:
the chip raises the line, the MCU wakes, nothing polls over SPI.

**GDO2 — carrier sense.** Asserted whenever there is energy on the
channel, whether or not a valid packet follows. This is what lets the
receiver tell two very different silences apart:

-   **Carrier heard, no valid packet** — two transmitters overlapped and
    garbled each other. The schedule is intact; ignore it and wait for
    the next cycle.
-   **No carrier at all** — the transmitter has drifted outside the
    guard window, run flat, or gone out of range. This is a genuine sync
    loss and warrants acquisition mode.

With GDO0 alone the two are indistinguishable — both are simply "no
packet" — so a one-off collision can push the receiver into a full
acquisition window, which costs about as much energy as seven hours of
normal running (§16.3, §18). Collision probability rises with the number
of transmitters, so GDO2 is wired from the start rather than retrofitted
when the indoor transmitter arrives.

Both lines cost one GPIO each and nothing else: no components, no
standing current.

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
      | RTC wake shortly before one unit's predicted arrival
      v
Wake MCU, wake CC1101
      |
Enter RX for that unit's window
      |
Timestamp the arrival, update that unit's clock model
      |
CC1101 sleep, MCU deep sleep
      |
      | once per unit per cycle -- two windows merge into one
      | when the arrivals fall within a window of each other (§18)
      v
after the last arrival of the cycle:
process measurements, update the display if necessary
```

The transmitters free-run and never listen, so the receiver is not
waiting for a scheduled instant it handed out — it is predicting one it
inferred. Every arrival is a drift sample, and the model built from
those samples is what lets the window shrink toward the packet
([`arrival-tracking.md`](arrival-tracking.md)).

Optimizing this listening window is likely to produce larger energy
savings than optimizing the final few microamps of MCU sleep
consumption.

## 8. I²C Environmental Sensors

**All environmental sensors live on a transmitter's I²C bus.** The
receiver has no external I²C bus and no sensor of any kind (§4, §12).

``` text
transmitter nRF52840 SDA (D4) ----+---- SHT45   0x44   outdoor units
                                  |
transmitter nRF52840 SCL (D5) ----+---- BMP390  0x77   indoor unit
```

I²C addresses in the system:

-   **SHT45: 0x44** — fixed, cannot be changed.
-   **Waveshare BMP390: 0x77** by default, changeable to 0x76 via a
    solder pad.

They cannot collide, so any combination of the two can share one bus.
Modules are operated at **3.3 V** so the bus stays compatible with the
nRF52840, and both provide their own pull-ups.

The Sense variant's on-board IMU sits on a separate internal I²C bus
(`Wire1`, pins P0.07/P0.27) and cannot conflict with anything on the
external bus (see §3.1).

### Sensors Are Detected, Not Configured

A transmitter probes its I²C bus once at boot and reports whatever
responds. Which sensors are fitted is a property of the assembled unit,
not of the firmware image, so **one transmitter build serves every
unit**: outdoor units answer at 0x44, an indoor unit at 0x77, and a unit
carrying both reports both.

This is why the barometer is an *optional* part rather than a fixed one
(§10), and it is what makes §19's future expansion cheap — fitting
another I²C sensor needs no firmware variant and no new pin.

### Why I²C Rather Than the Transmitter's Free Pins

A transmitter uses far fewer pins than the receiver and has pads to
spare, so pin count does not force a bus on it. I²C is chosen
anyway because every additional sensor after the first is then free:
two pins carry any number of devices, and the spare pads stay available
for things that genuinely need a dedicated line — the rail switch below,
an interrupt, a wake signal.

**The bus itself costs nothing measurable.** Pull-up resistors only draw
current while a line is actually held low, which happens for a few
milliseconds per five-minute cycle; averaged out this is under 0.01 µA,
against a transmitter idle budget of ~5 µA (§16.4).

### The Sensor Rail Is Switched

What *does* cost something is the sensor **module's** standby current,
and it is the dominant term rather than a rounding error. The Adafruit
SHT45 breakout carries an LDO and a hard-wired power LED that together
draw on the order of 190 µA — some 40× the whole transmitter idle budget
— none of which appears in the Sensirion die's 0.4 µW
(`lessons-learned/breakout-boards-are-not-their-chips.md`).

So a transmitter spends one of its spare pads on a **P-FET high-side
switch on the sensor module's supply**, defaulting to off through reset
and boot exactly as the e-paper's does (§11). Powered for tens of
milliseconds per cycle, any module's standby averages to nothing, which
answers the BMP390's unmeasured ~2 µA (§10) on the same terms. The switch
is fitted on every unit, not only the ones whose module is known to
misbehave.

This is a property of the carrier board, not of the bus: the same module
would cost the same on any interface. I²C remains the right choice for
the reasons above.

## 9. SHT45 (Outdoor Transmitters)

The SHT45 provides temperature and relative humidity at each of the two
outdoor transmitter sites — the only places in the system where those
quantities actually differ.

It communicates over I²C and requires:

-   3.3 V.
-   GND.
-   SDA.
-   SCL.

Key figures: address **0x44** (fixed), supply 1.08–3.6 V, idle
consumption ≈ 0.4 µW.

**That last figure is the die's, and the Adafruit breakout it arrives on
draws some 190 µA** — an LDO and a hard-wired power LED, neither of them
in the Sensirion datasheet
(`lessons-learned/breakout-boards-are-not-their-chips.md`). It is why the
sensor rail is switched (§8).

No dedicated GPIO is required beyond the I²C bus and that shared switch.

An indoor SHT45 is the most likely first extension of the indoor
transmitter (§19). It would share that unit's existing bus with the
BMP390 at no additional pin cost, and needs no firmware variant, because
sensors are detected at boot (§8).

## 10. Waveshare BMP390

A **Waveshare BMP390 module** measures atmospheric pressure. It is an
**optional** part of the indoor transmitter (§19), not part of the
receiver: pressure is a whole-locality quantity, so one sensor serves
the whole system, and the natural place for it is the unit that is
already indoors.

*Optional* here means fitted or not fitted per unit, resolved at boot by
probing the bus (§8). No firmware change is needed to add or remove it.

Operate it in I²C mode (the module's default) at address 0x77. The
module carries an onboard level translator and is 3.3 V / 5 V
compatible; operate it at 3.3 V. It provides its own bus pull-up
resistors, so no external pull-ups are needed.

**Indoors is the right place for it.** An outdoor enclosure must be
vented for a barometer to read at all, and a vented box in wind reads
low from dynamic pressure; condensation on the port is a further failure
mode. Neither applies indoors. The boot-probe design does not *prevent*
fitting the module to an outdoor unit — it would work unchanged — but
the reading would be worse.

Its standby current (~2 µA) is a figure for the chip, not for the board
carrying that translator, and is unmeasured either way. It costs the
indoor unit nothing regardless, because the module sits behind the same
switched sensor rail every transmitter has (§8, §16.4).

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
    Parking RST low between refreshes, and the pull-down that holds it
    there when firmware is not running, are a second line of defence
    below — not a replacement for it.
-   **Minimum interval between refreshes is 180 s.** This directly
    constrains the receive schedule: with every transmitter reporting
    every 5 minutes, the receiver must **coalesce a whole cycle's
    readings into a single refresh**, not refresh once per received
    packet. This holds for two transmitters and for three.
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

### Permanent Rail, Parked Panel

The module's 3.3 V supply comes straight off the regulator. **There is
no load switch**, and there does not need to be: the whole receiver —
sleeping MCU, CC1101 in power-down, and this module permanently powered
with its controller in deep sleep — idles at **4.38 µA**
(`lessons-learned/rx-e-paper-and-cc1101-experiments.md`). That is below
the 4.55 µA a bare XIAO draws on its own
(`lessons-learned/power-entry-into-the-xiao.md`), so the carrier board
around the panel — controller, level shifters, boost circuitry — adds
nothing this design can resolve. The deep-sleep command takes the whole
module down, not just the panel.

**Why not gate the rail anyway, to be safe?** A load switch here spends
a GPIO — §12 has exactly one to spare — plus a P-FET and its gate
pull-up, to delete a budget row that already measures zero. It also
brings obligations of its own: every line into an unpowered panel has to
be driven low, or the module back-powers itself through its input
protection diodes and the switch saves nothing. That means series
resistors in the shared CLK and DIN branches, which the radio also uses,
and a parking rule on the SPI bus. Real cost, no measurable saving.

**A pull-down on RST buys the one thing a switch would be worth.** A
switch defaulting to *off* would make the first mandatory rule above —
the one that destroys the panel if it is ever left awake — a hardware
guarantee rather than a firmware one, and it would hold through reset,
brownout and boot. A **100 kΩ resistor from the panel's RST line to
ground** gives the same guarantee with one part instead of three:
whenever the MCU is not driving RST, the controller is held in reset and
cannot be driving the panel. It covers exactly the cases firmware cannot
— a board sitting in the bootloader, an unflashed unit, a hung MCU
between the watchdog's bite and the next boot — for ~0.2 µA on average,
because RST is only high during the ~2 s of a refresh.

Firmware carries the rest of the rule:

-   The deep-sleep command is issued at the end of every refresh, on
    every path including the failure ones.
-   **RST is held low between refreshes**, so a parked panel is in reset
    and not merely asleep. It is also the way out of a stalled update:
    RST low drops the drive immediately, whatever the controller
    believes it is doing.
-   **CS is parked high.** The panel stays powered while the radio uses
    the shared SCK and MOSI, so it has to be deselected or it will read
    the radio's traffic as commands. This is the one discipline the
    permanent rail adds rather than removes.

Waking still costs a full re-initialisation, which is why RST stays
wired: a panel coming out of deep sleep needs the hardware reset and the
whole init sequence, every time.

## 12. GPIO Budget

The XIAO nRF52840 has relatively few exposed GPIOs, so GPIO allocation
is an important design constraint. It binds on the **receiver only** — a
transmitter uses roughly half the pads and has spares (§19).

This section explains why the budget works out. The pad-by-pad
assignment, and the connector-level wiring for every module, are in
[`receiver-wiring.md`](receiver-wiring.md).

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
-   CC1101 GDO2.

That is 10 signals against 11 available pads, leaving **one spare**.
Concretely:

``` text
Pad   nRF52840   Fixed function      Assigned to
----  ---------  ------------------  ---------------------
D0    P0.02      GPIO/analog         (free choice)
D1    P0.03      GPIO/analog         (free choice)
D2    P0.28      GPIO/analog         (free choice)
D3    P0.29      GPIO/analog         (free choice)
D4    P0.04      I2C SDA (no bus)    (free choice)
D5    P0.05      I2C SCL (no bus)    (free choice)
D6    P1.11      UART TX             (free choice)
D7    P1.12      UART RX             (free choice)
D8    P1.13      SPI SCK             CC1101 + e-paper
D9    P1.14      SPI MISO            CC1101
D10   P1.15      SPI MOSI            CC1101 + e-paper
```

Only D8/D9/D10 are fixed by peripheral hardware. The receiver has no
I²C bus, so D4/D5 are ordinary GPIO here — leaving **eight free-choice
pads for seven remaining signals**: e-paper CS, DC, RST and BUSY;
CC1101 CS, GDO0 and GDO2. One pad is left over.

Using D4--D7 as plain GPIO is safe: D4/D5 carry no bus in this device,
and the serial console runs over native USB CDC rather than hardware
UART1, so nothing else needs D6/D7.

One note for whoever freezes the assignment: nRF52840 GPIOs all reset to
input with the buffer disconnected, so **every line into the panel
floats through reset and boot**. That is why RST carries a pull-down to
ground (§11) — it is the only line whose floating state can destroy
something.

**What the spare pad is not spent on:**

-   **Power-gating the CC1101.** It is shut down with its own `SPWD`
    strobe, a firmware responsibility rather than a hardware guarantee,
    and a switch would buy nothing measurable: the 4.38 µA idle figure
    in §11 was taken with this radio wired and asleep in the circuit. The
    failure mode a gate would cover — a hung MCU leaving the radio in RX
    at ~15 mA, flattening the pack in about a week — is covered well
    enough by the watchdog.
-   **An external status LED or a button.** The display itself reports
    device state, and USB-C is the maintenance interface (§13, §14).
-   **A pack-voltage divider.** The receiver cannot gauge its own
    battery: `analogReadVDD()` reads the *regulated* 3V3 rail, which
    stays flat until the pack is nearly gone
    (`lessons-learned/power-budget-and-onboard-telemetry.md` §6). This is
    deliberate. A standalone battery-monitor-and-alarm device clipped to
    the pack does the same job independently of the firmware, for less
    than a pad and a pair of resistors are worth here.
-   Battery voltage sensing does **not** consume a pad in any case: the
    board's own divider is on the internal P0.31 (`PIN_VBAT`) with enable
    on P0.14. It sits on the BAT charger node, which this design does not
    use.

**If the budget needs to grow**, the drop-in escape hatch is the
**XIAO nRF52840 Sense Plus** (PlatformIO board
`seeed-xiao-afruitnrf52-nrf52840-sense-plus`), which is the same MCU and
footprint but breaks out 9 additional GPIOs on castellated SMD pads on
the underside — roughly 6 of which are usable as general GPIO. It
requires SMD-soldering the board down rather than using header pins.

The important optimization is bus sharing:

-   **SPI:** CC1101 + e-paper. **This is what makes the design fit.**
    Giving each device its own SCK and MOSI would require 13 pins
    against 11 available.
-   **I²C:** none on the receiver. Moving every sensor onto a
    transmitter is what freed D4 and D5 — one of which carries the
    e-paper's DC line, the other being the budget's only spare (§4, §8).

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

### 16.1 Power Entry Into the XIAO

The regulator's 3.3 V enters at the **3V3 pin**, back-feeding the
on-board LDO's output. The **BAT pads stay unconnected.** Measurements
in `lessons-learned/power-entry-into-the-xiao.md`.

Back-feeding costs nothing measurable — 4.55 µA idle at the 3V3 pin,
against a ~5 µA published board figure for the same System ON state, and
the nRF52840 plus the flash already account for 4.16 µA of it. Back-fed,
the on-board LDO's input side is unpowered, so its quiescent current is
out of the total and only leakage through it remains.

**Why not the BAT pad**, which carries the published low-power figures
and looks like the designed route:

-   **The on-board BQ25101 Li-ion charger is wired to it.** Whenever
    USB-C is connected, the charger drives current into whatever sits on
    BAT. Against 3 × AA that means charging non-rechargeable cells,
    which gas and leak; against a regulator output it pushes that node
    toward 4.2 V, backwards into a pin built to be an output. USB-C is
    routine in this design (§14), so this is every session, not an edge
    case.
-   **The on-board LDO cannot step 3.3 V up to 3.3 V.** Feeding the
    regulator's output into BAT puts that LDO in dropout, so the rail
    sags under load — reintroducing exactly the failure that rules out
    the TLV62569 in §16.2, on the one rail the panel needs held (§11).

Feeding the AA pack straight to BAT and letting the on-board LDO make
the rail keeps the charger hazard, and adds a third fault: an LDO cannot
boost, so the rail follows the pack down once it falls below 3.3 V.

With USB-C connected the on-board LDO holds the rail at 3.32 V and the
external regulator, held above its setpoint, stops switching. The pack
supplies nothing while USB is connected, and an external source below
3.32 V cannot drag the rail down — which is what makes this route safe
alongside the routine USB-C workflow.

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
       e-paper module, controller asleep (§11)         0    below resolution
                                                  ---------
       whole board, measured                       4.38 µA
                                                 ----------
load on the 3.3 V rail                            ~191 µA
```

**Idle is almost entirely the MCU.** The 4.38 µA is measured with the
whole receiver assembled — radio and panel both wired and both asleep
(`lessons-learned/rx-e-paper-and-cc1101-experiments.md`) — and it lands
on the datasheet sum for the XIAO alone. With no sensor on the board,
nothing else draws meaningfully between refreshes. Do not chase the
last tenth of a microamp here — this measurement does not resolve one
(`lessons-learned/power-budget-and-onboard-telemetry.md` §8).

The regulator's own quiescent current does **not** belong in that
column: it is drawn at VIN, on the other side of the converter, and adds
to the battery current below rather than to the rail load.

**Converting to battery current.** Load current is drawn at 3.3 V;
battery current is drawn at the pack voltage, which starts at 4.5 V and
ends at 3.0 V. Power is what is conserved, so:

``` text
I_batt = (3.3 V x I_load) / (efficiency x V_pack)  +  regulator Iq
```

At ~191 µA of load (≈ 630 µW), with a nanoamp-Iq converter:

``` text
fresh    V_pack 4.5 V    buck mode      ~150 µA from the cells
mid      V_pack 3.6 V    near unity     ~190 µA
flat     V_pack 3.0 V    boost mode     ~240 µA
```

Note the direction: with fresh cells the pack supplies **less** current
than the load draws, because the converter trades voltage for current.
Standby behaves the same way — the ~4.5 µA sleeping load costs about
3.6 µA from the cells when fresh, rising to ~5.7 µA when flat.

Both easy mistakes here — treating Iq as the standby cost, and summing
rail-side load with VIN-side quiescent — are written up in
`lessons-learned/power-budget-and-onboard-telemetry.md` §1.

Averaged across the discharge curve the pack supplies roughly **190 µA**
against ~2500 mAh of usable AA capacity. What the regulator's idle
current is worth, holding everything else fixed:

``` text
regulator     battery drain    runtime      cost
-----------   -------------   ---------   ---------------
nanoamp Iq         194 µA      1.47 yr    --
11 µA Iq           205 µA      1.39 yr    -5%,  -29 days
35 µA Iq           229 µA      1.25 yr    -15%, -82 days
```

**Idle is only ~2 % of the receiver's load, so the regulator is a
second-order choice here.** The RX window and the display refresh
together are ~98 % of the budget, which is the durable result and
confirms the principle in §18: shortening the RX window and suppressing
unnecessary refreshes are worth far more than microamps of standby.

That ordering holds only while the active side stays this expensive. The
2 s RX window is a placeholder that §18 argues should be ~100 ms, and
as the active side shrinks the regulator's share grows:

``` text
receiver configuration        load     nanoamp    35 µA Iq   penalty
---------------------------  -------  ---------  ----------  -------
RX 2 s,    refresh 5 min      191 µA   1.47 yr    1.25 yr     -15%
RX 100 ms, refresh 5 min       90 µA   3.13 yr    2.26 yr     -28%
RX 100 ms, refresh 15 min      36 µA   7.70 yr    3.96 yr     -49%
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
per 300 s cycle, charge drawn from the 3.3 V rail  (outdoor unit)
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
  sensor module, rail switched off (§8)              0
  load-switch leakage                           ~0.1 µA   unmeasured
  pack-voltage divider, 2 x 4.7 MΩ (§20)        ~0.5 µA
                                              ---------
                                               ~5.0 µA

load on the 3.3 V rail                          ~6.2 µA   idle is ~80%
```

The idle estimate holds: a built outdoor unit on the production firmware
idles at 5.1 µA measured at the pack, TPS63900 and divider included
(`lessons-learned/tx-firmware-1213-bench.md`).

**The transmitter only ever talks**, and has no receive path at all
([`arrival-tracking.md`](arrival-tracking.md)) — so the block above is
the whole radio cost, not a baseline waiting for a correction window to
be added to it. Listening 10 ms per cycle for a timing correction would
have added 160 µA·s of radio and ~60 µA·s of MCU, taking the rail load
from ~6.2 µA to ~6.9 µA and the runtime from 24.9 to ~23.6 years. That
is not why the reverse channel is absent: at shelf-life-limited runtimes
the difference buys nothing either way. It is absent because the
receiver can model each transmitter's clock from arrival times alone,
which means the firmware for a reverse channel never has to exist at
either end.

The sensor row is zero because the module's rail is switched, not
because the sensor is cheap: the Adafruit SHT45 breakout draws ~190 µA
powered, which is why the switch exists
(`lessons-learned/breakout-boards-are-not-their-chips.md`). Powered for
tens of milliseconds per cycle it adds ~6 µA·s to the active column
above — inside the rounding.

Against ~1200 mAh of AAA lithium primary capacity at a mid-pack 4.3 V:

``` text
regulator     battery drain    runtime    idle+Iq share of drain
-----------   -------------   ---------   ----------------------
nanoamp Iq         5.5 µA      24.9 yr             81%
11 µA Iq          16.3 µA       8.4 yr             94%
35 µA Iq          40.3 µA       3.4 yr             97%
```

**On the transmitter the regulator is essentially the entire power
budget.** A 35 µA part is seven times everything else in the device
combined and turns a pack that would otherwise outlive its own shelf
life into a 3.4-year consumable. For scale, 1 %/yr self-discharge on
that pack is only ~1.4 µA-equivalent, so with a nanoamp part the
**cells' own chemistry, not the circuit, becomes the limit** — plan on a
decade rather than the arithmetic's 25 years.

**Awake time is the other first-order variable.** At ~6 mA, every extra
100 ms of wake time per cycle costs ~2 µA — nearly half the entire idle
budget. A transmitter that cold-boots from System OFF and runs a full
Arduino init every cycle can easily spend more energy awake than asleep.
Keep the MCU in System ON with RTC wake, and keep the wake path short.

**The indoor transmitter's idle is the same as an outdoor unit's**, and
for the same reason: its sensor sits behind the same switch. The
Waveshare BMP390 module's ~2 µA standby would otherwise have been larger
than everything on that board except the MCU, and it is unmeasured — a
figure for the chip, on a board carrying a level translator (§10). Left
ungated it would have cost the unit roughly a quarter of its runtime on
an estimate nobody had checked.

That is the general shape of the argument for the switch. It removes the
one row in a transmitter's budget that is neither measured nor
controllable, whatever module happens to be fitted, which is what lets
§8's "fit any I²C sensor" claim stay true without re-doing this
arithmetic each time.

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

Fitting the same TPS63900 in every unit is the simplest answer and the
current plan (`devices.md`), but a mixed BOM is legitimate: if only one
low-Iq part can be sourced, it belongs in a transmitter.

Worth evaluating for the transmitters specifically: their only reason to
carry a regulator at all is to cap the fresh pack's ≈ 5.4 V against the
nRF52840's 3.6 V absolute maximum. A cell count or supply topology that
stays inside 1.8–3.6 V without conversion removes the regulator — and
therefore its entire idle cost — from the dominant term of the
transmitter budget. Not yet analysed; the cell chemistry and its
end-of-life voltage decide whether it is viable.

### 16.6 Which Device Pays

**When a cost can be placed on either device, it goes on the receiver.**
This is a design requirement, and it decides questions the two budgets
above cannot — cases where the same work could be done at either end and
the arithmetic alone does not choose. Arrival tracking
([`arrival-tracking.md`](arrival-tracking.md)) is where it binds
hardest: the receiver does all the listening, all the clock modelling
and all the searching, and a transmitter holds no state about the link
at all.

The justification is **serviceability, not runtime**. The receiver is
indoors, reachable, and runs on three AA cells that take a minute to
change. A transmitter is outdoors in a weatherproof enclosure that has
to be opened, on AAA lithium primaries chosen for sub-zero operation.
The two are not comparable jobs even when the two energies are.

The second reason is that a transmitter has nothing to gain from the
headroom. §16.4 puts its life at the **cells' shelf life** rather than
at the circuit's drain, so microamps saved there buy no additional
service interval — while the receiver's 1.5 years is a real interval
that real work shortens.

**This is a tie-breaker for placement, not a licence to spend.** The
receiver's absolute runtime is the *shorter* of the two by roughly 7:1
(§16.3, §16.4), and its budget is dominated by two items — the RX window
and the display refresh — that are worth far more attention than
anything this rule redistributes. Placing a cost on the receiver is
correct; adding one there that need not exist is not.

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

-   **Receiver** — ~12 µA against a ~191 µA load is ~6 %. Real, but far
    smaller than the RX window (~107 µA) or the display refresh
    (~80 µA). Standby current is not what decides the receiver's battery
    life, and this section should not be treated as load-bearing for it.
-   **Transmitter** — ~12 µA is roughly **twice the transmitter's entire
    6.2 µA load** (§16.4). It would take pack drain from ~5 µA to
    ~17 µA, moving the device back from shelf-life-limited to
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

Three caveats before shrinking the window:

-   **Initial acquisition is a separate problem.** On first boot, or
    after losing sync, the receiver has no idea when the transmitter
    will speak and must listen across a full interval. The firmware
    needs an explicit acquisition mode distinct from the tracking mode
    described here. GDO2 carrier sense (§6) is what keeps that mode from
    being entered unnecessarily — to GDO0 alone, a collision is
    indistinguishable from silence.
    [`arrival-tracking.md`](arrival-tracking.md) bounds that mode, and
    shows how extrapolating a unit's clock model keeps most silences
    from ever reaching it.
-   **The drift above is between *every* pair of clocks, not just
    against the receiver.** Two free-running transmitters walk past each
    other continuously, and nothing can push them apart because neither
    listens. Giving each unit a deliberately different nominal interval
    (§19) is what turns that from a state into a crossing;
    [`arrival-tracking.md`](arrival-tracking.md) works out the rate and
    what it costs.
-   **CC1101 Wake-on-Radio (WOR) is not mentioned in this design.** The
    chip can duty-cycle its own receiver in hardware and raise GDO0 only
    on a valid preamble, without waking the MCU at all. Given that GDO0
    is already wired, this is worth evaluating as an alternative to
    tight MCU-side scheduling — it degrades far more gracefully when
    sync is lost.

CC1101 startup from SLEEP to RX is ~240 µs, which is negligible against
any of these intervals.

### One Window Per Arrival, Merged When They Collide

The receiver wakes once per predicted arrival rather than holding a
single window across all of them. Waking separately pays the guard once
per unit; one coalesced window pays the guard once but stays armed
through the dead air in between. Which is cheaper is one comparison:

> **Wake separately while one unit's window is narrower than the gap
> between arrivals. Merge when it is not.**

A ~20-byte packet at 38.4 kbaud is roughly 4 ms of airtime, so a window
is `2 × guard + 4 ms`. Against three units 50 ms apart the crossover
therefore sits at a **23 ms guard**, where one window exactly fills one
gap: `2 × 23 + 4 = 50`.

``` text
guard    3 separate windows   one window spanning 100 ms   RX contribution
------   ------------------   --------------------------   ---------------
 10 ms          72 ms                    124 ms             3.8 / 6.6 µA
 23 ms         150 ms                    150 ms             8.0 / 8.0 µA
100 ms         612 ms                    304 ms            32.6 / 16.2 µA
```

Below that line per-unit windows win by more the more units there are;
above it the coalesced window does. Nothing has to be chosen in advance
— the receiver computes the cheapest cover for whatever arrival times it
currently predicts. The panel still refreshes once at the end of the
cycle rather than per packet (§11), which is unaffected either way.

**So the guard, not the arrival pattern, is what sets the receiver's
radio cost**, and the guard is set by how well the receiver models each
transmitter's clock ([`arrival-tracking.md`](arrival-tracking.md)). A
100 ms guard costs more than the receiver's entire idle budget (§16.3);
a 10 ms guard costs 3.8 µA. That is where the work is.

## 19. Transmitter Devices

Three transmitters are specified. **Two are built** — the outdoor units.
The third, indoor unit is a documented plan, not current hardware.

The pin-level map, the connector-level wiring for every module and the
assembly gotchas are in
[`transmitter-wiring.md`](transmitter-wiring.md). This section explains
what the device is and why.

Every transmitter contains:

-   Seeed Studio XIAO nRF52840 Sense.
-   CC1101 radio.
-   Battery power supply (3 × AAA lithium primary or NiMH per
    `devices.md`).
-   Zero or more I²C sensors, detected at boot (§8), on a **switched
    rail** (§8).

Which sensor goes where:

``` text
unit          sensor              address   status
-----------   -----------------   -------   ------------------
Outdoor 1     SHT45               0x44      built
Outdoor 2     SHT45               0x44      built
Indoor        BMP390 (optional)   0x77      planned, not built
```

**GPIO is not tight on a transmitter.** SCK/MISO/MOSI and SDA/SCL take
five fixed pads, CC1101 CS and GDO0 take two free-choice pads, and four
free-choice pads are left over. Two are already spent, on the things the
receiver does not carry: the sensor rail switch §8 requires, and a
divider that lets the unit report its own pack voltage (§20) — which
`analogReadVDD()` cannot do, because it reads the regulated rail. Two
remain, which is why sensors can still be added without revisiting the
pin assignment.

The transmitters operate periodically rather than continuously.

One cycle:

``` text
sleep until deadline D(n) = D(0) + n x interval    (absolute, in RTC ticks)
  |
power the sensor rail, read whichever sensors were found at boot, rail off
  |
read the pack voltage, build the packet
  |
sleep until D(n) + fixed offset
  |
wake CC1101, transmit the packet, CC1101 sleep
  |
feed the watchdog, print the cycle's log if USB is attached
  |
back to the top, for D(n+1)
```

**There is no listening step, and no branch in that cycle depends on
anything the receiver did.** A transmitter free-runs on its own fixed
interval and never opens a receive window. The receiver infers each
unit's true period from the arrivals themselves and places its windows
from that model ([`arrival-tracking.md`](arrival-tracking.md)) — which
is the same information a returned correction would have carried, kept
on the side that can act on it without a packet.

**A transmitter is idle-dominated, unlike the receiver.** One
transmission costs milliseconds where the receiver's guard window costs
seconds, so ~80 % of a transmitter's energy is spent doing nothing at
all (§16.4). Two consequences shape the firmware and the BOM: the
regulator's quiescent current is the single largest term in the budget
(§16.5), and the cycle must not cold-boot — every extra 100 ms of wake
time per cycle costs ~2 µA, nearly half the entire idle budget. Sleep in
System ON with RTC wake, and keep the wake path short.

### The Cycle in Firmware

What the diagram does not show, and why:

-   **Deadlines are absolute.** Each wake is reached with
    `vTaskDelayUntil()` from an anchor that advances by exactly one
    interval, never by a sleep started after the work — so the period is
    exact whatever the work costs. They are counted in FreeRTOS ticks,
    not `millis()`: the tick count wraps every 48.5 days, and `millis()`
    jumps there instead of wrapping
    (`lessons-learned/time-is-counted-in-ticks.md`).
-   **The packet goes out at a fixed offset after the deadline**, not
    when the reading is ready, so nothing the measurement does moves the
    arrival the receiver predicts
    ([`arrival-tracking.md`](arrival-tracking.md), *Sizing the Window*).
    If a measurement ever runs past the offset, the packet goes out late
    and the log says so. The first packet leaves right after boot.
-   **The radio is the only reason to skip a packet.** A sensor that was
    not found at boot, or that fails this cycle, makes the packet smaller
    and never stops it: the receiver's tracking needs the arrival more
    than the value.
-   **GDO0 is polled during the transmission, not slept on.** Startup
    plus air time is ~6 ms at ~6 mA, about 36 µA·s per cycle; sleeping
    through it would save at most ~0.12 µA averaged, under 2 % of the
    ~6.2 µA rail load (§16.4), for an interrupt handler, a timeout path
    and a GPIOTE channel to arm and disarm every cycle. A transmitter's
    life is set by its cells' shelf life rather than its drain (§16.4),
    so those microamps buy nothing.
-   **The watchdog runs through sleep.** One that pauses while the CPU
    sleeps never fires on the hang that matters — firmware stuck asleep
    with nothing left to wake it. It runs in sleep, pauses only while a
    debugger has the CPU halted, times out after two intervals, and is
    fed once per cycle after the radio is back in SLEEP, whether or not
    the packet went out, so a dead radio module does not become a reboot
    every ten minutes. Once started it cannot be stopped short of a
    reset, and the soft reset that starts an upload does not stop it:
    it keeps counting through the bootloader and into the next firmware
    (`lessons-learned/tx-firmware-1213-bench.md`). With a timeout of
    minutes an upload finishes first. Whether that next firmware can
    change the timeout before the following reset is unverified.
-   **Nothing is printed before the packet is out.** The cycle's log goes
    to USB after the transmission, so an attached serial monitor cannot
    move the transmit instant.
-   **The LED speaks once, at the end of boot.** Powering a unit —
    fitting or changing its pack, or an upload on the bench — is the
    only time anyone is looking at it, so that is when it reports: green
    once every part is up, then blue if the pack reads at least 3.2 V or
    six short red flashes if it reads lower. Blue means a pack was read
    and is good, so no reading at all (no pack, no divider) is red.
    3.2 V is a chosen figure, not a limit of the circuit: the unit runs
    on well below it, to the regulator's 1.8 V minimum input (§16.2), so
    red asks for fresh cells and is not a failure. A few seconds of light
    once per boot costs nothing against §16.4; lit between cycles it
    would shine for nobody.
-   **The flash chip is touched only at boot**, to identify it and send it
    to deep power-down, where it stays (§16.4).

### Transmission Intervals

Each transmitter has a unique device ID so the receiver can tell its
packets apart, and its own **nominal interval**, deliberately different
from the others':

``` text
unit          interval   device ID
-----------   --------   -----------------------------------
Outdoor 1        300 s   reserved
Outdoor 2        301 s   reserved
Indoor           302 s   reserved; nothing transmits here yet
```

There is no slot table and no allocated transmit instant. The units
free-run, so their arrival times slide against each other continuously
and the receiver tracks each one on its own
([`arrival-tracking.md`](arrival-tracking.md)).

**Distinct intervals are what keep two units off each other.** Nothing
can push a free-running transmitter aside — it never listens — so two
units with closely matched crystals could sit on top of each other for
weeks and one would simply be lost. One second in 300 is 3333 ppm, two
orders of magnitude above any clock drift, so the units slide past each
other at a fixed rate that no temperature can stall: a crossing roughly
every 25 h, costing a packet or two out of the 288 each unit sends a
day.

A transmitter cannot be told its **device ID** over the air, so the ID
comes from whichever source §20 settles on, and the interval comes from
the same source, needing no mechanism of its own. Until that is settled,
every unit sends unit ID 0 on the 300 s interval (§20).

### The Indoor Transmitter — Planned, Not Built

The indoor transmitter carries the system's barometer (§10). It is the
same hardware as an outdoor unit with a different sensor fitted, and runs
the same firmware image, because sensors are detected at boot rather than
compiled in (§8).

**Today it exists only in this document.** Two outdoor transmitters are
built, and the receiver carries no code for a third unit. The receiver
will gain a **compile-time switch** to enable it — deliberately not
runtime discovery, which would mean carrying logic for a transmitter that
is absent by design and would buy nothing. Enabling it means reflashing
the receiver, which USB-C already serves (§14).

Consequences worth stating plainly:

-   **The system has no pressure measurement until this unit is built.**
-   Its device ID and interval are already reserved (above), so building
    it disturbs nothing the other units are doing.
-   It is the natural home for further sensors. An indoor SHT45 (§9) is
    the most likely: it shares the existing bus at no pin cost and needs
    no firmware variant. Two spare pads remain beyond that.
-   Being indoors and close to the receiver, it should transmit at
    **reduced output power**. At +10 dBm a metre away, the signal
    reaches the receiver at roughly −5 to −15 dBm — near the top of the
    CC1101's usable input range, where the front end can be
    desensitised. Turning it down costs nothing, since TX is a small
    part of a transmitter's budget (§16.4).

## 20. Radio Protocol Considerations

Every packet carries:

-   Protocol/version identifier.
-   Transmitter ID.
-   Packet sequence number.
-   **Which measurements this packet carries** — the sensor set differs
    per unit and is discovered at boot (§8), so the payload cannot be a
    fixed shape.
-   Sensor measurements.
-   Battery information.
-   Error/integrity protection.

The byte layout is specified as the `radio-packet` capability in
OpenSpec; *Why the Packet Has This Shape*, below, is the reasoning
behind it. The CC1101 supplies the framing and the CRC, and the fields
above are what make each packet unambiguous and versionable.

**Traffic runs one way only.** Transmitters transmit and the receiver
listens; there are no receiver-originated packet types, because a
transmitter has no receive path at all
([`arrival-tracking.md`](arrival-tracking.md)). Every packet on the air
is a measurement report, which is why the list above is the whole
protocol rather than one of several frame types.

One thing cannot change without reflashing every unit in the system:
the **device ID** of each transmitter, including the one reserved for
the indoor unit (§19). Nothing can be assigned over the air, so this
constraint does not go away on its own.

### Why the Packet Has This Shape

-   **Values travel in physical units**, as fixed-point integers, not as
    raw sensor words. The packet then describes the quantity rather than
    the part that measured it, so a different sensor changes only the
    transmitter. Raw words would not stay raw anyway: the BMP390's
    pressure compensation needs 21 bytes of per-chip calibration
    constants that cannot ride in every packet, so its value would be
    converted on the transmitter regardless. Calibration corrections
    stay on the receiver (§15) either way.
-   **Humidity is signed and never clamped.** The SHT45's conversion
    yields −6 to 119 %RH, and Sensirion suggests clamping to 0–100. The
    receiver's calibration (§15) needs exactly the near-saturation
    readings — fog, dew — that a clamp would flatten, so the receiver
    clamps for display, after calibrating.
-   **A presence mask says which values follow, in bit order.** A set
    bit means the packet carries a valid value. A decoder reads the bits
    it knows and ignores higher ones, so a new quantity takes the next
    free bit with no space reserved in advance and no version bump;
    pressure gets its bit together with the barometer (§19). The version
    byte changes only when an existing field changes meaning.
-   **There is no fault flag.** Why a value is missing — not fitted,
    failed this cycle, removed — the receiver infers from the unit's
    history, which it keeps anyway.
-   **The sequence number is 32 bits and restarts at 0 on every boot.**
    It never wraps in service, so a decrease always means a reboot, and
    it also lets the receiver detect missed and duplicated packets and
    measure the link's reliability. Sixteen bits would wrap after ~227
    days at 300 s, and telling a wrap from a reboot would then depend on
    elapsed time.
-   **Every packet carries the reason for the last reset.** A brownout
    points at the cells and a watchdog reset at the firmware — two
    different trips outside. The core latches the register before
    `setup()`, and `telemetry.cpp` already decodes it.
-   **The pack voltage is sent where a divider is fitted** and left out
    where none is. The board cannot measure its pack unaided, because
    `analogReadVDD()` reads the *regulated* rail, which stays flat until
    the pack is nearly gone
    (`lessons-learned/power-budget-and-onboard-telemetry.md` §6); the
    divider is in [`transmitter-wiring.md`](transmitter-wiring.md).
-   **Integrity is the CC1101's hardware CRC-16**, with no CRC of our
    own. A packet from someone else's CC1101 on TI's default sync word
    still has to pass that CRC, the version byte and a known unit ID.
    The default sync word stays: TI chose it for its correlation
    properties, and a home-made one would trade those for a problem
    nobody has observed here.

### How a Transmitter Learns Which Unit It Is — Unresolved

Sensors are discovered at boot (§8), but identity is not discoverable.
The two outdoor units are the same board carrying the same SHT45 at the
same address, so nothing on the bus distinguishes them — and each needs
its own device ID and its own interval (§19). Four ways to close it, in
order of what they cost:

-   **The nRF52840's factory `DEVICEID`**, looked up in a table compiled
    into the shared image. No hardware, no standing current, nothing to
    assemble wrong. The table must be edited if a board is replaced.
-   **A strap pad to GND**, read once at boot with the internal pull-up
    enabled and the pull-up then disabled, so nothing stands. Survives a
    firmware reflash and identifies the *enclosure* rather than the
    board. One pad is reserved for this in
    [`transmitter-wiring.md`](transmitter-wiring.md).
-   **A compile-time define per unit.** Cheapest to write and the one
    that breaks §8's single-image property.
-   **Written over USB-C at commissioning**, through the same serial
    command interface §14 already specifies, and stored beside the
    calibration data (§15). No pad, no table, and the single-image
    property survives — at the price of a cable per unit before it goes
    outside, and of identity living in flash that a reflash must not
    erase.

Undecided, but **bounded**: a transmitter never receives
([`arrival-tracking.md`](arrival-tracking.md)), so there is no
assign-over-the-air option to wait for. Identity has to be resolved
before a unit is sealed into its enclosure.

Until then every transmitter sends **unit ID 0**, runs on the 300 s
interval and transmits at the radio driver's 0 dBm — enough while there
is no receiver to tell the units apart. Settling identity means
reflashing every transmitter.

### Regulatory — Not Yet Checked

The system operates at **433 MHz**. Only the transmitters ever radiate —
the receiver has no transmit path — so this applies to three devices at
~4 ms per interval, not to four. Depending on region, the 433 MHz ISM
band carries **duty-cycle restrictions** on transmit time. A five-minute
reporting interval with short packets is almost certainly compliant, but
**this has not been verified against local regulations** and should be
before the design is finalised. It also argues against any future
"transmit more often" change being made casually.

## 21. Development Environment

Development is performed on macOS using VS Code and PlatformIO.

One PlatformIO project builds every firmware, each as its own
environment in `platformio.ini` and from its own directory under
`firmware/`. A module more than one firmware uses — the radio driver,
the flash, the on-board telemetry, the packet codec — lives in
`firmware/shared/`. A module only transmitters use, such as the SHT45
driver, lives with the transmitter firmware instead, because a receiver
must never bring up I²C ([`receiver-wiring.md`](receiver-wiring.md)).

### Host Tests Check the Logic, the Bench Checks the Hardware

Code that only computes — the packet codec, the unit conversions — is
unit-tested on the Mac, in a native PlatformIO environment. So is the
transmitter's cycle: each driver's header is the interface, and the
build decides whether the board's `.cpp` or a hand-written fake stands
behind it. A fake records what it was asked and returns what the test
scripted, so a test can run the real cycle through a slow sensor, a
dead radio or the 48.5-day tick wrap in microseconds.

The seam is our own module headers, not the Arduino API. Faking `SPI`
or `digitalWrite()` would only check register choreography against
something that knows nothing about the chip.

Fakes check that the firmware does what we believe the hardware needs;
they cannot check what the hardware needs. Every entry in
`lessons-learned/` is of the second kind — a current leak, a silent SPI
anomaly, a wait the core shortens — and none of them would have shown
against a fake. Drivers, current and timing are verified on the bench,
and a fake changes whenever the bench overturns the assumption it
encodes.

## 22. Receiver Wiring Topology

What connects to what, in shape. **Which pad carries which signal is in
[`receiver-wiring.md`](receiver-wiring.md)**, along with the
connector-level tables and the assembly gotchas.

``` text
                    3 × AA
                       |
                3.3 V regulator
                       |            into the XIAO's 3V3 pin (§16.1)
          +------------+------------+
          |            |            |
          v            v            v
       nRF52840      CC1101      e-paper VCC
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
          +---- GPIO <----------- CC1101 GDO0   packet received
          +---- GPIO <----------- CC1101 GDO2   carrier sense
          |
          +---- GPIO ------------ e-paper CS
          +---- GPIO ------------ e-paper DC
          +---- GPIO ------------ e-paper RST   100 kΩ to GND (§11)
          +---- GPIO <----------- e-paper BUSY
          |
          +---- USB-C ------------ development
                                   calibration
                                   diagnostics

   no I²C bus: every sensor lives on a transmitter (§8)
```

## 23. Current Design Decision

The receiver is a **pure radio-and-display node**: no sensors, no
buttons, everything it shows arrives over the air.

-   **Controller:** Seeed Studio XIAO nRF52840 Sense.
-   **Radio:** CC1101 over shared SPI, with GDO0 (packet received) and
    GDO2 (carrier sense) both wired (§6).
-   **Display:** Waveshare 4.2-inch e-paper over shared SPI on the
    permanent rail, with the mandatory sleep/180 s/24 h handling rules
    of §11.
-   **Sensors:** none. Temperature and humidity come from the two
    outdoor transmitters; pressure will come from the indoor
    transmitter once it is built (§19).
-   **GPIO:** 10 signals into 11 pads, one spare (§12).
-   **User interface:** No physical buttons.
-   **Configuration/calibration:** USB-C.
-   **Power:** 3 × AA batteries through a wide-input buck-boost
    regulator. Buck-boost is **mandatory** here because the panel cannot
    take a sagging rail; low quiescent current is merely desirable, so
    the **TPS63900** is preferred and the **TPS63802** is acceptable at
    roughly 5 % of runtime (§16.5). Availability is unconfirmed. The
    rail enters the XIAO at the 3V3 pin, not the BAT pad (§16.1).
-   **Operating strategy:** Deep sleep for the majority of the time,
    waking once per predicted transmitter arrival and never
    transmitting. Shortening the RX window is the largest available
    saving (§18).

Each transmitter is the same controller and radio plus whatever I²C
sensors are fitted, on 3 × AAA lithium primary, wired per
[`transmitter-wiring.md`](transmitter-wiring.md). Its priorities are
inverted: no display, so no rail-voltage constraint, and ~80 % of its
energy goes to idle — which makes a **nanoamp-Iq regulator** and a short
wake path the two decisions that matter (§16.4, §16.5). Having pads to
spare, it also does two things the receiver cannot: it **switches its
sensor module's rail** (§8), and it **measures its own pack voltage**
(§20).

**Built today: two outdoor transmitters and the receiver.** The indoor
transmitter and its barometer are specified here but not implemented,
and the receiver will enable it with a compile-time switch (§19). Until
that unit exists the system reports temperature and humidity only.

The architecture prioritizes **low standby consumption, minimal hardware
complexity, long battery life, and reliable scheduled radio operation**
over always-available physical controls or Wi-Fi connectivity.
