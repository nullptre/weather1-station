# Receiver Wiring — Pin Assignment of Record

This is the pin-level map for the **receiver**. It is the assignment to
build against; `hardware-architecture.md` §12 explains why the budget
works out and §22 shows the same thing as a topology sketch.

The budget is exactly full — 11 signals into 11 pads, zero spare — so
changing one line here means finding another to give up, or moving to the
XIAO nRF52840 Sense Plus (§12).

Transmitters are not covered here — see
[`transmitter-wiring.md`](transmitter-wiring.md). They use seven of the
eleven pads and have room to spare (§19).

> **The assembled receiver has D2 and D5 the other way round** — e-paper
> DC on D2, CC1101 GDO2 on D5. Swapping those two wires is the whole of
> the rework, and nothing else about the unit changes.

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

D8/D9/D10 are locked to SPI by the hardware. The remaining eight pads
are free choice, and eight signals need them, so the only decision is
which pad carries which signal. The CC1101 takes the whole right column
plus D2, which puts all three of its GPIO lines on the same pads a
transmitter uses ([`transmitter-wiring.md`](transmitter-wiring.md)); the
e-paper takes what is left of the left column.

## Assignment

``` text
Pad   nRF52840   Signal                          Direction
----  ---------  ------------------------------  -------------------
D0    P0.02      e-paper BUSY                    input
D1    P0.03      e-paper RST                     output
D2    P0.28      CC1101 GDO2  (carrier sense)    input, interrupt
D3    P0.29      e-paper CS                      output
D4    P0.04      e-paper rail switch             output, active LOW
D5    P0.05      e-paper DC                      output
D6    P1.11      CC1101 GDO0  (packet received)  input, interrupt
D7    P1.12      CC1101 CSN                      output, active LOW
D8    P1.13      SCK   -- CC1101 and e-paper     output
D9    P1.14      MISO  -- CC1101 only            input
D10   P1.15      MOSI  -- CC1101 and e-paper     output
```

CC1101 CSN, GDO0 and GDO2 sit on **the same pads as on a transmitter**
(D7, D6 and D2), so the shared radio driver takes the same pin constants
in both firmwares. The e-paper fills in around them: none of its five
lines cares which pad it gets, so the radio's assignment is the one that
gets to be fixed.

D4/D5 are the hardware I²C pads and D6/D7 the hardware UART pads. Both
pairs are ordinary GPIO in this device: there is no I²C bus (§8), and the
serial console runs over native USB CDC rather than UART1.

## XIAO ↔ CC1101

| XIAO | CC1101 | Note |
|---|---|---|
| 3V3 | VCC | **3.3 V only** — not 5 V tolerant, supply or signals |
| GND | GND | |
| D8 | SCK | shared with the e-paper |
| D9 | MISO — also labelled SO or GDO1 | not shared |
| D10 | MOSI — also labelled SI | shared with the e-paper |
| D7 | CSN | |
| D6 | GDO0 | packet received — and packet sent whenever the receiver transmits a config or timing packet ([`scheduling-protocol.md`](scheduling-protocol.md)). Which event the pin reports is an `IOCFG0` write, not a wire |
| D2 | GDO2 | configure for carrier sense |
| — | ANT | 433 MHz antenna |

Silkscreen labels and header order vary between CC1101 module vendors.
**Match by name, not by position.**

## XIAO ↔ E-Paper

The Waveshare module ships with an 8-wire cable. The colours below are
Waveshare's usual scheme; verify against the table printed for your own
module before trusting them.

| XIAO | E-paper | Colour | Note |
|---|---|---|---|
| *switched 3.3 V* | VCC | gray | through the load switch, below |
| GND | GND | brown | permanently connected — only the positive side is switched |
| D10 | DIN | blue | shared with CC1101 MOSI; **1 kΩ in series** |
| D8 | CLK | yellow | shared with CC1101 SCK; **1 kΩ in series** |
| D3 | CS | orange | |
| D5 | DC | green | |
| D1 | RST | white | |
| D0 | BUSY | purple | |

The two series resistors go **only in the e-paper's branch**, not in the
CC1101's. They limit how much charge the shared bus can inject into the
unpowered panel — see *Back-powering* below.

## The Load Switch

A P-channel MOSFET as a high-side switch. The load is 8 mA at refresh, so
almost any logic-level part will do — AO3401A, DMG2301L or similar.

| MOSFET | Connect to |
|---|---|
| Source | 3.3 V rail (regulator output) |
| Drain | e-paper VCC (gray wire) |
| Gate | **D4**, plus a 100 kΩ resistor from gate up to 3.3 V |

The pull-up resistor is the entire point of the arrangement:

``` text
D4 state              Gate voltage    Switch    Panel
-------------------   ------------    ------    ---------
floating (reset,      3.3 V, held     OFF       unpowered
boot, MCU hung)       by the pull-up
driven HIGH           3.3 V           OFF       unpowered
driven LOW            0 V             ON        powered
```

Gate at the same voltage as source means Vgs = 0, which is off. So the
panel is unpowered unless firmware deliberately asks for it, through
reset, brownout and the whole of boot — which is the hardware backstop
§11 wants for the rule that permanently destroys the panel.

Two side effects of the 100 kΩ, both benign:

- While the panel is powered, 33 µA flows through the resistor into the
  GPIO sinking low. That happens only during a refresh, so it averages
  ~0.33 µA against a ~191 µA load (§16.3).
- The resistor slows the gate edge to tens of microseconds, which limits
  inrush into the module's bulk capacitance. This is useful, not a
  compromise.

An integrated load-switch IC with an **enable-high** input and a
pull-down resistor achieves the same default-off behaviour, with an
active-high control line instead. Either is acceptable; the discrete
P-FET is cheaper and has lower leakage.

## Power

``` text
3 x AA  ->  3.3 V buck-boost regulator  -+-> XIAO 3V3 pin (pad 12)
                                         +-> CC1101 VCC
                                         +-> P-FET source -> e-paper VCC
```

All grounds are common.

**The rail enters the XIAO at the 3V3 pin, and the BAT pads stay
unconnected.** BAT is wired to the on-board BQ25101 Li-ion charger,
which drives current into that node whenever USB-C is plugged in — into
non-rechargeable AA cells, or backwards into the regulator's output.
USB-C is routine here (§14), so this is every session. §16.1 has the
full reasoning.

Back-feeding the 3V3 pin is safe alongside that USB-C workflow: with USB
connected the XIAO's own LDO holds the rail at 3.32 V, the external
regulator sits above its setpoint and stops switching, and the pack
supplies nothing. Idle current measured this way is 4.55 µA
(`lessons-learned/power-entry-into-the-xiao.md`).

USB-C goes to the XIAO's own connector: firmware, serial logs,
diagnostics and calibration (§14).

## What Is Deliberately Not Connected

So a builder does not go looking for it:

- **No I²C bus.** Every sensor is on a transmitter (§8).
- **No buttons** (§13), **no status LED** — the display reports state and
  USB-C is the maintenance interface (§14).
- **No pack-voltage divider.** A standalone battery alarm on the pack
  does that job independently (§12).
- **No CC1101 power gate.** It sleeps on the `SPWD` strobe; there is no
  pad left, and the watchdog is the backstop (§12).
- **Nothing on the BAT pads.** The pack feeds the regulator, and the
  regulator feeds the 3V3 pin — see *Power* above for why BAT is unsafe
  here.

## Gotchas

**Never call `Wire.begin()` on the receiver.** D4/D5 are the hardware I²C
pads. There is no bus here, but a library that calls `Wire.begin()` would
reconfigure the e-paper's rail switch and DC line out from under the
firmware.

**Back-powering through the shared bus.** A powered-down chip whose input
pins are being driven will feed itself through its input protection
diodes, and the load switch then saves nothing. CS, DC and RST are
dedicated lines, so drive them low while the rail is off. SCK and MOSI
**cannot** be held low — they are shared with the CC1101 and must toggle
for radio traffic. Park them low whenever the SPI bus is idle, keep the
1 kΩ series resistors in the panel's branch, and measure what still gets
through. This is a bench question, not a calculation.

**Both devices are SPI mode 0**, so no mode switching between them. About
4 MHz suits both.

**CSN low wakes the CC1101 from sleep.** Do not toggle it casually to
poll something — that is a milliamp-scale mistake against a microamp
budget (§18).

**Powering the panel is not the same as waking it.** After switching the
rail on, let it settle, then pulse RST and run the full initialisation.
Waking from panel sleep needs that re-initialisation anyway, which is why
RST stays wired (§11).

## Where the Reasoning Lives

| Question | Section |
|---|---|
| Why the budget is exactly full | `hardware-architecture.md` §12 |
| Why the e-paper rail is switched | `hardware-architecture.md` §11 |
| Why GDO2 is wired | `hardware-architecture.md` §6 |
| When and why the receiver transmits | `scheduling-protocol.md` |
| Why there is no I²C bus | `hardware-architecture.md` §8 |
| Why power enters at 3V3, not BAT | `hardware-architecture.md` §16.1 |
| What the parts are | `devices.md` |
| Panel handling rules that destroy hardware | `hardware-architecture.md` §11 |
