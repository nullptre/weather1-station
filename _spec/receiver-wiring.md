# Receiver Wiring — Pin Assignment of Record

This is the pin-level map for the **receiver**. It is the assignment to
build against; `hardware-architecture.md` §12 explains why the budget
works out and §22 shows the same thing as a topology sketch.

The budget is 10 signals into 11 pads, so **D4 is spare**. One pad of
slack, not a licence to spend it — §12 lists what it is deliberately not
spent on. Beyond that the escape hatch is the XIAO nRF52840 Sense Plus
(§12).

Transmitters are not covered here — see
[`transmitter-wiring.md`](transmitter-wiring.md). They use seven of the
eleven pads and have room to spare (§19).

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
are free choice and seven signals need them, so the only decisions are
which pad carries which signal and which one is left over. The CC1101
takes the whole right column plus D2, which puts all three of its GPIO
lines on the same pads a transmitter uses
([`transmitter-wiring.md`](transmitter-wiring.md)); the e-paper takes
what is left of the left column, and D4 falls out spare.

## Assignment

``` text
Pad   nRF52840   Signal                          Direction
----  ---------  ------------------------------  -------------------
D0    P0.02      e-paper BUSY                    input
D1    P0.03      e-paper RST                     output
D2    P0.28      CC1101 GDO2  (carrier sense)    input, interrupt
D3    P0.29      e-paper CS                      output
D4    P0.04      --- spare ---                   leave unconnected
D5    P0.05      e-paper DC                      output
D6    P1.11      CC1101 GDO0  (packet received)  input, interrupt
D7    P1.12      CC1101 CSN                      output, active LOW
D8    P1.13      SCK   -- CC1101 and e-paper     output
D9    P1.14      MISO  -- CC1101 only            input
D10   P1.15      MOSI  -- CC1101 and e-paper     output
```

CC1101 CSN, GDO0 and GDO2 sit on **the same pads as on a transmitter**
(D7, D6 and D2), so the shared radio driver takes the same pin constants
in both firmwares. The e-paper fills in around them: none of its four
lines cares which pad it gets, so the radio's assignment is the one that
gets to be fixed.

D4/D5 are the hardware I²C pads and D6/D7 the hardware UART pads. Both
pairs are ordinary GPIO in this device: there is no I²C bus (§8), and the
serial console runs over native USB CDC rather than UART1.

## XIAO ↔ CC1101

| XIAO | CC1101 | Note | wire |
|---|---|---|---|
| 3V3 | VCC | **3.3 V only** — not 5 V tolerant, supply or signals | black |
| GND | GND | | red |
| D8 | SCK | shared with the e-paper | gray |
| D9 | MISO — also labelled SO or GDO1 | not shared | green |
| D10 | MOSI — also labelled SI | shared with the e-paper | purple |
| D7 | CSN | | orange |
| D6 | GDO0 | packet received, so the MCU can sleep through the RX window instead of polling it. The receiver never transmits ([`arrival-tracking.md`](arrival-tracking.md)), so the pin has only this one meaning | brown |
| D2 | GDO2 | configure for carrier sense | yellow |
| — | ANT | 433 MHz antenna | |

Silkscreen labels and header order vary between CC1101 module vendors.
**Match by name, not by position.**

## XIAO ↔ E-Paper

The Waveshare module ships with an 8-wire cable. The colours below are
Waveshare's usual scheme; verify against the table printed for your own
module before trusting them.

| XIAO | E-paper | Colour | Note |
|---|---|---|---|
| 3V3 | VCC | gray | permanent rail, no switch — §11 |
| GND | GND | brown | |
| D10 | DIN | blue | shared with CC1101 MOSI |
| D8 | CLK | yellow | shared with CC1101 SCK |
| D3 | CS | orange | |
| D5 | DC | green | |
| D1 | RST | white | **100 kΩ to GND**, below |
| D0 | BUSY | purple | |

## The RST Pull-Down

One resistor, 100 kΩ, from the white RST wire to ground. It is the only
part this display needs beyond the cable.

The panel is destroyed permanently if it is left powered and awake
(§11), and it sits on the permanent rail, so something has to hold it
harmless whenever firmware is not driving RST. nRF52840 pads reset to input
with the buffer disconnected, so D1 floats through reset, through boot,
in the bootloader, and on a board that has never been flashed. The
pull-down makes every one of those states *reset*, and a controller in
reset is not driving the panel.

``` text
D1 state                            RST     Panel
---------------------------------   -----   -------------------------
floating (reset, boot, bootloader,  0 V     held in reset
unflashed board, MCU hung)          by the pull-down
driven LOW  (parked between         0 V     held in reset
refreshes)
driven HIGH (refresh in progress)   3.3 V   running
```

It costs 33 µA while RST is high, which is only the ~2 s a refresh
takes: ~0.2 µA averaged against a ~191 µA load (§16.3).

## Power

``` text
3 x AA  ->  3.3 V buck-boost regulator  -+-> XIAO 3V3 pin (pad 12)
                                         +-> CC1101 VCC
                                         +-> e-paper VCC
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
- **No CC1101 power gate.** It sleeps on the `SPWD` strobe, and the
  4.38 µA idle measurement was taken with it wired and asleep in the
  circuit — a gate would save nothing. The watchdog is the backstop
  (§12).
- **No switch on the e-paper rail.** Its VCC goes straight to 3V3; the
  module draws nothing measurable with its controller asleep (§11).
- **Nothing on the BAT pads.** The pack feeds the regulator, and the
  regulator feeds the 3V3 pin — see *Power* above for why BAT is unsafe
  here.

## Gotchas

**Never call `Wire.begin()` on the receiver.** D4/D5 are the hardware I²C
pads. There is no bus here, but a library that calls `Wire.begin()` would
reconfigure the e-paper's DC line out from under the firmware — and D4,
being spare, gives no warning at all.

**Two powered devices on one bus.** Unlike a switched panel, this one is
live whenever the radio is talking, so **CS must be parked high** — the
panel is deselected by default and only selected for its own traffic. A
panel left selected reads the radio's bytes as commands.

**Both devices are SPI mode 0**, so no mode switching between them. About
4 MHz suits both.

**CSN low wakes the CC1101 from sleep.** Do not toggle it casually to
poll something — that is a milliamp-scale mistake against a microamp
budget (§18).

**Releasing RST is not the same as waking the panel.** Take RST high,
let it settle, then pulse RST and run the full initialisation. A panel
coming out of deep sleep needs that re-initialisation every time, which
is why RST stays wired (§11).

## Where the Reasoning Lives

| Question | Section |
|---|---|
| Why the budget works out, and what the spare pad is not for | `hardware-architecture.md` §12 |
| Why the e-paper rail is not switched | `hardware-architecture.md` §11 |
| Why GDO2 is wired | `hardware-architecture.md` §6 |
| How the receiver knows when each transmitter will speak | `arrival-tracking.md` |
| Why there is no I²C bus | `hardware-architecture.md` §8 |
| Why power enters at 3V3, not BAT | `hardware-architecture.md` §16.1 |
| What the parts are | `devices.md` |
| Panel handling rules that destroy hardware | `hardware-architecture.md` §11 |
