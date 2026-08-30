# Lessons Learned — A Breakout Board Is Not Its Sensor

Recorded 2026-08-30, from reading vendor schematics while writing
[`../transmitter-wiring.md`](../transmitter-wiring.md).

Evidence tiers are the ones defined in
[`power-budget-and-onboard-telemetry.md`](power-budget-and-onboard-telemetry.md).

## The rule

**A sensor datasheet's idle current describes the die. It says nothing
about the board that die is soldered to.** Hobby breakouts exist to be
convenient — 5 V tolerance, a regulator, level shifting, a power LED —
and every one of those conveniences is a standing load. At a
single-digit-microamp idle budget they are not overheads, they are the
budget.

The architecture already applies this reasoning to the e-paper module
([`../hardware-architecture.md`](../hardware-architecture.md) §11), where
the panel's < 0.017 mW is explicitly refused as a figure for the carrier
board. **The same trap was live in the SHT45 row of the transmitter
budget** (§16.4) until the schematic was read.

## The case that proved it: Adafruit SHT45, PID 5665

Read out of Adafruit's published EagleCAD schematic
(`adafruit/Adafruit-SHT40-PCB`, `Adafruit SHT45.sch`): [DS]

| Ref | Part | Wired |
|---|---|---|
| U2 | **AP2127K-3.3** LDO | IN and EN to VIN, OUT to the internal 3.3 V rail |
| D1 | green LED | anode via R1 = **10 kΩ** to the internal 3.3 V rail, cathode to GND |
| Q2 | BSS138 dual N-FET | I²C level shifter |
| R3 | 10 kΩ ×4 | pull-ups, two per bus side |
| X1 | SHT45 | on the internal 3.3 V rail |

What that costs, powered at 3.3 V:

``` text
AP2127K-3.3 quiescent                          ~60 µA   [DS]
D1 through R1, continuously lit             ~70-130 µA   estimated
SHT45 die, idle                                0.08 µA   [DS]
                                            -----------
                                            ~130-190 µA  [TBM]
```

The LED range is the spread of green forward voltages at ~100 µA; the
figure to trust is a meter, not this table. Either end of it dwarfs
everything else.

**There is no jumper.** R1 is a plain 0603 in series with D1, hard-wired
across the rail. The LED is on whenever the board is powered.

### What this does to the transmitter

Against a specified idle of ~5 µA, the module is **30–40× the entire
device**. Runtime on 3 × AAA lithium primary falls from the
shelf-life-limited decade §16.4 projects to roughly **a year**:

``` text
rail load          battery drain    runtime
---------------   --------------   ----------
6.2 µA (spec)          5.5 µA       24.9 yr → shelf-life limited
~136 µA                 116 µA        ~14 mo
~196 µA                 167 µA        ~10 mo
```

### Adafruit does disclose part of it

The product page lists "idle current 80 nA" followed by *not including
on-board regulator quiescent* — true, and easy to read past. The LED is
not mentioned in the specifications at all. Neither number appears
anywhere in the Sensirion datasheet, which is the document a power
budget naturally reaches for.

## The fix: switch the rail, do not measure it

[`../transmitter-wiring.md`](../transmitter-wiring.md) gates the module's
VIN from D3 through a P-channel high-side switch — the same circuit the
receiver uses on the e-paper. Powered for tens of milliseconds per
five-minute cycle, ~190 µA averages to under 0.02 µA and the whole
question disappears, whatever the module actually draws.

Removing D1 and bypassing U2 with a solder bridge would also work, and
would need no pad. It is rework on an assembled unit, and it fixes only
the parts you knew to look for. Gating fixes the ones you did not.

## Where else this is still open

Every module in the system, and none of them measured: [TBM]

- **Waveshare BMP390** — the indoor transmitter's barometer. Carries an
  onboard level translator, so it has the same class of circuitry. §16.4
  budgets ~2 µA for it, which is the *chip's* figure. The same rail
  switch covers it, which is one reason the transmitter's switch is
  wired on every unit rather than only the outdoor ones.
- **CC1101 modules** — usually bare (chip, balun, crystal, passives), but
  vendors vary and some carry a power LED. One LED would be 200× the
  radio's 0.2 µA sleep current. Check the board you actually have.
- **The regulator breakout** — a TPS63900 on someone else's carrier board
  can arrive with a power LED defeating the nanoamp part it was chosen
  for. This is the most expensive place for this mistake, because the
  regulator is the whole transmitter budget (§16.5).

## How to check, in ten seconds

Meter in series with the module's supply, module idle, nothing else
attached. Read it before believing any datasheet number, and before
believing this file. A power LED is also visible: look at the board in a
dark room with the rail up.
