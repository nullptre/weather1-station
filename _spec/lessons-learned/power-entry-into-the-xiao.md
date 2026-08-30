# Lessons Learned — Power Entry Into the XIAO

Measured 2026-08-30 on a bare XIAO nRF52840 Sense running the receiver
firmware, fed from a bench supply on GND + 3V3, with no CC1101 and no
e-paper attached.

Evidence tiers are the ones defined in
[`power-budget-and-onboard-telemetry.md`](power-budget-and-onboard-telemetry.md).
Everything below is **[MSR]** — measured on our own board — unless
marked otherwise.

## The decision

The regulated 3.3 V enters the XIAO at the **3V3 pin**, back-feeding the
on-board LDO's output. The **BAT pads stay unconnected.** The reasoning,
including why the BAT pad is rejected, is in
[`../hardware-architecture.md`](../hardware-architecture.md) §16.1; this
file holds the measurements that settled it.

## Back-feeding costs nothing measurable: 4.55 µA idle

USB disconnected, 3.3 V into the 3V3 pin:

| Phase | Current into 3V3 |
|---|---:|
| active (LEDs blinking) | 1.3 mA |
| idle | **4.55 µA** |

Compare like for like. The widely published 2.4 µA is **System OFF** —
no RAM retention, no RTC. This firmware runs **System ON** with all
256 kB retained and the RTC ticking, whose published board-level figure
is ~5 µA. So 4.55 µA back-fed is at or slightly under the published
figure for the same state, and the reverse-leakage worry that made this
route look risky does not show up at all.

The budget accounts for nearly all of it: the nRF52840 in System ON with
full RAM retention (3.16 µA [DS]) plus the P25Q16H in deep power-down
(1.0 µA [DS]) come to 4.16 µA, leaving roughly **0.4 µA** for the entire
rest of the board.

Part of why it lands so well is structural: **back-fed, the on-board
LDO's input side is unpowered**, so its own quiescent current is absent
from the total and only leakage through it remains. Powering through BAT
would put that LDO in circuit and running.

Two things follow. Power entry is not a lever worth optimising — the
routes are within a microamp of each other, against a ~191 µA receiver
average (`../hardware-architecture.md` §16.3). And the firmware's flash
and QSPI power-down work is now confirmed against real hardware rather
than datasheet arithmetic —
[`power-budget-and-onboard-telemetry.md`](power-budget-and-onboard-telemetry.md)
§3 predicted ~4.2 µA for these parts.

## The board runs far below 3.3 V; the panel is what does not

Voltage swept on the 3V3 pin, USB disconnected:

| 3V3 input | Behaviour |
|---|---|
| 3.3 V | normal |
| 2.8 V | normal |
| 2.53 V | normal |
| 2.24 V | blue LED dark, green and red dim but working |
| 1.94 V | red only, dim, still blinking |
| 1.6 V | nothing |

The MCU keeps running to about 1.9 V, consistent with the nRF52840's
1.7 V minimum, and the LEDs fail first because their forward voltages
are the highest thing on the board.

**This is not headroom.** The MCU surviving a sagging rail says nothing
about the e-paper panel, which needs a real 3.3 V
(`../hardware-architecture.md` §11). It is the measurement behind
requirement 1 in §16.2 binding on the display alone: everything else in
both devices keeps working far below any pack's end voltage.

## With USB connected, the on-board LDO owns the rail

Same setup, USB-C plugged in. The firmware reports `VDD 3320 mV`
whatever the external supply is set to — 3.0 V and 2.6 V both leave the
rail at 3320 mV. The board runs from USB and the external source
contributes nothing.

Two consequences, both wanted:

- **Plugging in USB-C cannot brown out the rail.** An external source
  sitting below the LDO cannot drag the rail down to meet it. USB-C is
  routine here — firmware, logs, calibration
  (`../hardware-architecture.md` §14) — so this is the property that
  makes the 3V3 route safe rather than merely acceptable.
- **The pack is not drained during USB work.** The AA cells supply
  nothing while USB is connected.

The rail sits at 3.32 V rather than 3.30 V. Harmless — everything on the
board is rated to 3.6 V — but it is why an external supply set to
exactly 3.3 V delivers ~0.00 mA. It is the lower of the two sources.

## A bench supply sinks current where a buck-boost cannot

With USB connected and the bench supply set below the rail, the supply
reads **negative** current: it is absorbing, not delivering.

| Bench supply set to | Current at 3V3 | Rail |
|---|---:|---:|
| 3.3 V | ~0.00 mA | 3320 mV |
| 3.0 V | −1.45 mA | 3320 mV |
| 2.6 V | −1.64 mA | 3320 mV |

**This is a property of the instrument, and the real circuit will not do
it.** A buck-boost regulator has no path to absorb milliamps backwards
into its output; held above its setpoint it stops switching and idles.
Reading these numbers as a leakage path in the XIAO would be wrong.

The data says as much directly. If a resistance sat between the rail and
the supply, current would scale with the difference across it:

| Difference from the 3.32 V rail | Current | Implied resistance |
|---:|---:|---:|
| 0.32 V | 1.45 mA | 221 Ω |
| 0.72 V | 1.64 mA | 439 Ω |

The difference more than doubles while the current rises 13 %. That is a
saturating source of roughly 1.3–1.8 mA — consistent with the supply's
own internal preload discharging a 3.32 V rail, not with a resistive
path through the board.

**To emulate a real regulator on the bench, put a Schottky diode in the
supply's positive lead** — anode at the supply, cathode at 3V3 — and add
~0.3 V to the setpoint to cover its drop. The diode blocks reverse
current, so the reading goes to a clean 0.00 mA.

## Reading the min-VDD field

The minimum in `VDD 3320 mV (min 2402, max 3322)` is tracked **since
boot**, so it reports whatever the supply was doing at power-up. After a
bench sweep that started low, a minimum of 2402 mV is the boot voltage,
not a sag. Reset the board before trusting a minimum.
