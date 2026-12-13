# Lessons Learned — Power Budget and On-Board Telemetry

Recorded 2026-08-29, from research done while adding voltage/temperature
telemetry to `firmware/experiments-tx/src/main.cpp`.

Scope: what the receiver can measure about its own power, what the real
idle-current numbers are, and which of them threaten the **~10 µA idle**
target.

This file quantifies several questions that
[`../hardware-architecture.md`](../hardware-architecture.md) raises but
deliberately leaves open — §16 (regulator quiescent current), §18 (guard
interval), §22 (clock drift). It does not replace that document.

## Evidence Tiers

Every number below is tagged, because they are not equally trustworthy:

- **[DS]** — read directly out of the manufacturer datasheet during this
  research. Trust it as a typical value; still subject to part-to-part
  spread and temperature.
- **[SRC]** — read out of the installed framework source on this machine,
  with file and line. Exact and verifiable.
- **[COM]** — community-measured figure. Indicative only.
- **[MSR]** — **measured on our own board**, with the date. Exact for this
  hardware and this framework version.
- **[TBM]** — **to be measured.** Not yet verified on our hardware.

---

## 1. The Headline Finding: the Regulator Dominates Everything

**A commodity 3.3 V buck module — the TLV62569 is the worked example —
draws 35 µA quiescent on its own.** That is what rules the whole class
out of this design.

From the TI datasheet Electrical Characteristics table, verbatim: [DS]

```
IQ    Quiescent current into VIN pin    Not switching    TYP 35 uA
ISD   Shutdown current into VIN pin     EN = 0 V         TYP 0.1  MAX 2 uA
```

That is **3.5× the entire ~10 µA idle target**, drawn continuously from
the battery, no matter what the firmware does. It is roughly **ten times**
the sleeping MCU. At light load the converter sits in PFM/power-save and
is mostly not switching, so the "not switching" 35 µA is the applicable
figure, not a worst case.

**Consequence: the ~10 µA system idle target is unreachable with this
regulator.** No amount of firmware work changes that. Every other
optimization in this document is worth single-digit microamps; this one
part is worth 35.

If ~10 µA system idle is a firm requirement, the regulator has to be a
nanoamp-class part. Iq is the right spec to **shortlist** on: a
regulator whose quiescent current is already several times the sleeping
load can never be efficient at that load, which is exactly the
TLV62569's problem. Parts in the right class, as starting points for
evaluation rather than recommendations:

- Buck, ~60 nA Iq class (e.g. TPS62840) — keeps buck efficiency for the
  radio-TX current spikes.
- Buck, ~360 nA Iq class (e.g. TPS62740) — adds selectable output.
- LDO, ~25 nA Iq class (e.g. TPS7A02) — simplest, but an LDO wastes the
  4.5 V → 3.3 V headroom as heat, so it trades standby current against
  usable battery capacity. Probably wrong for 3×AA, possibly right for
  3×NiMH where the headroom is small anyway.

Final part choice is a hardware decision, not made here — **since made:
the TPS63900**, ≈ 92 % efficient at a 10 µA load.

**But "the regulator dominates" is a statement about idle, and how much
idle is worth depends on the device.** The same 35 µA costs the receiver
~15 % of its runtime and costs a transmitter roughly two thirds of its
life, because a transmitter has no display to refresh and no seconds-long
RX window to pay for. Never evaluate a converter's idle current in the
abstract — weigh it against that device's *active* budget. The
per-device arithmetic and the resulting part choice are in
hardware-architecture.md §16.3–§16.5.

### Two traps in regulator power accounting

Both were hit while building the §16.3 budget. Both are easy to repeat
on the next one.

**Iq stops being the number once a nanoamp part is fitted.** A low-Iq
converter idles at nanoamps but burst-switches to service the load: it
wakes, pulses the inductor, and sleeps again. The datasheet Iq is its
*no-load, not-switching* current, so it describes a state the part is
never in for long under real load — quoting it as the standby cost
overstates the part by orders of magnitude. What the burst cycle
actually costs is set by light-load **efficiency**. Shortlist on Iq;
budget on efficiency.

**Load current and battery current are different currents.** The load is
drawn at the 3.3 V rail; the battery supplies it at pack voltage, 4.5 V
falling to 3.0 V. They are related by power, not equality:

``` text
I_batt = (3.3 V x I_load) / (efficiency x V_pack)
```

So never add a rail-side load figure to a VIN-side quiescent figure —
they sit on opposite sides of the converter and do not sum. The
consequence is counter-intuitive and worth internalising: with fresh
cells in buck mode the pack delivers **less** current than the load
draws, and standby drain *rises* as the batteries flatten.

### NiMH interaction worth remembering

3×NiMH is ~3.6 V nominal, sagging toward ~3.3 V. A buck feeding a 3.3 V
rail from that is near dropout, and the TLV62569 advertises 100 % duty
cycle for lowest dropout — meaning it degrades to a pass-through and the
3V3 rail then **follows** the battery. That interacts with §6 below: in
that regime `analogReadVDD()` becomes a genuine battery gauge instead of
a flat 3.3 V reading.

---

## 2. nRF52840 Sleep Current — Confirmed, With a Correction

| Mode | Typ | Tier |
|---|---:|---|
| System ON, **full RAM retention**, RTC running | **3.16 µA** | [DS] |
| System ON, no RAM retention, wake on RTC, 3 V | 1.5 µA | [DS] |
| System OFF (XIAO board level, measured) | ~2.5 µA | [COM] |
| System ON + timer wake (XIAO board level, measured) | ~5 µA | [COM] |

The commonly repeated "2–3 µA" is optimistic. **3.16 µA is our applicable
figure** — the firmware retains all 256 kB, and FreeRTOS plus the Arduino
core give no practical way to drop RAM blocks.

Notes:

- Feeding a regulated source into the **3V3 pin** does not change this:
  3V3 on the XIAO *is* the nRF52840's VDD pin, and 3.3 V vs the
  datasheet's 3 V condition is negligible at these currents.
- Back-feeding 3V3 bypasses the on-board LDO and leaves its input
  unpowered, so the LDO's own quiescent current drops out of the total
  and only leakage through it remains. Measured board idle that way is
  **4.55 µA**, of which this row and the flash account for 4.16 µA —
  leaving ~0.4 µA for that leakage and everything else on the board
  ([`power-entry-into-the-xiao.md`](power-entry-into-the-xiao.md)).
- The firmware is already in this mode. `delay()` on this core is
  `vTaskDelay()`, and with `configUSE_TICKLESS_IDLE=1` the idle task
  stops the tick, arms RTC1 COMPARE0 and executes WFE. Nothing to change.
- System OFF is no alternative for a timed cycle: it can be left only
  through a reset or a pin change, never a timer, and it restarts the
  firmware from `setup()` instead of resuming [SRC: `systemOff()`,
  `cores/nRF5/wiring.c:128`].
- `analogWrite()` keeps the chip out of this mode. It hands the pin to a
  HardwarePWM instance and leaves the PWM peripheral running afterwards
  [SRC: `cores/nRF5/wiring_analog.cpp:69`], and a running PWM keeps
  requesting the 16 MHz clock even while the CPU is stopped. A pin that
  has to hold a level through sleep, such as an LED, is driven with
  `digitalWrite()`, which needs no clock and no peripheral.

**Source note:** the `infocenter.nordicsemi.com` PDF links are dead —
they 301 to the docs root. Every mirrored copy of the Product
Specification exceeds automated fetch size limits. The two figures above
come from Nordic's own **nRF52840 SoC Product Brief v3.0**.

---

## 3. Flash and QSPI Power-Down Are Both Mandatory

This is the biggest firmware-side saving, and it is **two separate
things** that do not substitute for each other.

### 3a. The flash chip — command `0xB9`

Puya P25Q16H, 2 MB, on the XIAO's QSPI pins: [DS]

| Parameter | Symbol | Typ |
|---|---|---:|
| Standby (powered, CS# high) | ISB1 | **18 µA** |
| Deep power-down (after `0xB9`) | ISB2 | **1.0 µA** |
| Active read @ 33 MHz | — | 2.0 mA |
| Active program/erase | — | 2.5 mA |

18 µA is **nearly twice the entire idle budget**, from a chip the
firmware does not yet even use. The chip powers up in standby after every
POR and stays there, so there is no passive state that avoids it.

The datasheet explicitly closes the obvious shortcut, verbatim:

> "When CS# goes high, it's only in standby mode not deep power-down
> mode. It's different from Standby mode."

Deselecting the chip does nothing. Only `0xB9` reaches ISB2.

Timing, which sets the firmware's delay constants: [DS]

| Symbol | Meaning | Value |
|---|---|---:|
| tDP | CS# high → deep power-down | 3 µs |
| tRES1 | CS# high → standby, without signature read | 8 µs |
| tRES2 | CS# high → standby, with signature read | 8 µs |

The current `FLASH_WAKE_US = 100` is correct with generous margin.

### 3b. The QSPI controller — nRF52840 anomaly 122

Once QSPI has been activated by `TASKS_ACTIVATE`, it **keeps drawing
current even after being disabled**. Reported impact: **630 µA → ~10 µA**
with the workaround applied. Two orders of magnitude — the single largest
saving available.

The workaround is an undocumented register poke, and the installed core
**does** implement it: [SRC]

```c
// nordic/nrfx/hal/nrf_qspi.h:669, inside nrf_qspi_disable()
*(volatile uint32_t *)0x40029054ul = 1ul;
```

Worth having confirmed — Adafruit carried an open feature request to add
this, so older core versions may lack it. Re-check after any framework
upgrade. It is reached via `flashTransport.end()` → `nrfx_qspi_uninit()`.

### Cost of getting it wrong

| Configuration | Idle |
|---|---:|
| MCU (3.16) + flash in DPD (1.0) | **~4.2 µA** ✓ |
| …flash left in standby instead | ~21 µA — 2× over |
| …QSPI left enabled instead | ~630 µA — 60× over |

### 3c. Entering deep power-down is easy; leaving it deadlocks the QSPI

**The QSPI peripheral cannot be activated while the flash is in deep
power-down — and `0xB9` above is what puts it there.** So the obvious
wake-up, sending `0xAB` through `flashTransport`, can never work: the
firmware locks itself out of the flash on its very first sleep.

`nrfx_qspi_init()` finishes by triggering `TASKS_ACTIVATE` and waiting for
`EVENTS_READY` [SRC: `nrfx/drivers/src/nrfx_qspi.c:156,160`]. Activating
makes the peripheral read the flash's status register. A sleeping chip
answers nothing, so `STATUS.SREG` reads `0xFF`, its write-in-progress bit
looks permanently set, `EVENTS_READY` never fires, and init returns
`NRFX_ERROR_TIMEOUT`. Every command issued afterwards times out too.

The trap is self-locking. A reset does not power-cycle the flash, so the
chip is still asleep at the next boot and the boot-time probe cannot reach
it either. **Only losing power clears it** — which makes a perfectly
healthy chip look dead or unpopulated across every reset and reflash.

Measured 2026-08-29, framework `1.10101.0`: [MSR]

| At `nrfx_qspi_init()` | Result | `NRF_QSPI->STATUS` |
|---|---|---|
| chip awake | `SUCCESS`, JEDEC `85 60 15` | `0x0000000A` — READY set, SREG `00` |
| chip in deep power-down | `TIMEOUT`, no transfer | `0xFF000002` — READY clear, SREG `FF` |

#### Which wake-up routes work

| Route | Result | [MSR] |
|---|---|:-:|
| `0xAB` via `flashTransport.runCommand()` | the transport cannot start | ✗ |
| Peripheral DPM: `IFCONFIG0.DPMENABLE` + `IFCONFIG1.DPMEN` + `DPMDUR` | activation still times out, `STATUS.DPM` reads 0 | ✗ |
| `0xAB` as a custom instruction with QSPI only `ENABLE`d, before `TASKS_ACTIVATE` | sometimes transfers, sometimes not | ✗ |
| **`0xAB` bit-banged over GPIO, then `flashTransport.begin()`** | **works, every time** | ✓ |

The peripheral's own DPM feature looks like the designed answer and is
not: its state machine only tracks DPM transitions it performed itself, so
it does not know that a chip slept any other way is asleep, and a reset
desynchronises it from the chip permanently. The half-initialised custom
instruction is worse than a clean failure — it is nondeterministic.

**The fix is `flashReleaseDeepPowerDown()` in `firmware/shared/flash.cpp`**:
drive the QSPI pins as GPIO, clock `0xAB` out MSB-first in SPI mode 0,
wait `FLASH_WAKE_US`, then start the transport. NOR flash has no minimum
clock frequency, so software SPI is legitimate here rather than a hack;
the byte costs ~16 µs, once per wake-up. Only `SCK`, `CS` and `IO0` carry
the command, with `WP#`/`HOLD#` driven high so the chip is neither
write-protected nor paused. Small bonus for the budget: those pins are
then left driven rather than floating when the transport is torn down.

#### The failure hides itself, which is why it cost a day

`Adafruit_FlashTransport_QSPI::readCommand()` returns `false` and **leaves
the caller's buffer untouched** when the transfer fails [SRC:
`qspi/Adafruit_FlashTransport_QSPI_NRF.cpp:141`]. Code that ignores the
return value reports whatever the buffer already held — and a buffer
zeroed at declaration prints a convincing `JEDEC 000000`, which reads as
"the chip is dead" instead of "the transport never started". Check the
return value, and print `NRF_QSPI->STATUS` next to it: `SREG 0xFF` with
`READY` clear names the cause outright.

Bit-banging the same pins is also the way to *prove* the chip is alive
independently of the peripheral. Reading the JEDEC id with the data line
pulled up and then pulled down, and getting `85 60 15` both times, shows
the chip is really driving the bus rather than the answer following the
pull.

---

## 4. The Sense Extras Are Powered Straight From GPIO Pins

The Sense variant adds an **LSM6DS3TR-C** 6-axis IMU and an
**MSM261D3526H1CPM** PDM microphone. This firmware uses neither, and
neither switches itself off.

### The topology: the GPIO *is* the rail

There is no load switch. Zephyr's devicetree for the identical board: [SRC]

``` dts
lsm6ds3tr-c-en {
    compatible = "regulator-fixed-sync", "regulator-fixed";
    enable-gpios = <&gpio1 8 (NRF_GPIO_DRIVE_S0H1 | GPIO_ACTIVE_HIGH)>;
    startup-delay-us = <3000>;
};
msm261d3526hicpm-c-en {
    compatible = "regulator-fixed";
    enable-gpios = <&gpio1 10 (NRF_GPIO_DRIVE_S0H1 | GPIO_ACTIVE_HIGH)>;
};
```

Two facts fall out of those two lines:

- **`GPIO_ACTIVE_HIGH` → LOW is off.** Independently confirmed by the
  Arduino core's own PDM driver, which drives the pin HIGH in `begin()`
  and LOW in `end()` [SRC: `libraries/PDM/src/PDM.cpp:132,165`].
- **`S0H1` — high drive on the `1` side — means the pin sources the
  chip's entire supply current.** You only need high drive if the pin
  *is* the supply. These are not enable inputs into a switch.

### The pins were left floating, which is the bad case

`initVariant()` configures the LEDs, `VBAT_ENABLE`, the charge-current
pin and QSPI CS, and **never touches these two** [SRC:
`variants/Seeed_XIAO_nRF52840_Sense/variant.cpp:58`]. They therefore kept
the nRF52840 GPIO reset state — input, input buffer disconnected, no
pull. Both supply rails floated, and each chip sat on an undriven rail in
an undefined state. `hardware-architecture.md` §3.1 already warned that
"if they are left floating or high, standby current will be significantly
higher".

### What the saving actually is

**Not** the gap between "powered" and "powered down". Datasheet
power-down figures are the wrong number here — and published values for
the LSM6DS3TR-C disagree anyway (3 µA and 6 µA both circulate, probably
confusing it with the older LSM6DS3). None of them apply, because the
firmware is not putting a powered chip into a low-power mode. It is
removing the supply.

With the pins driven LOW the rails are tied to ground and both chips draw
**zero**, exactly, no datasheet required. The saving is therefore
whatever they were drawing while floating — undefined by construction,
and settleable only with a meter. [TBM]

### Cost and placement

Two `digitalWrite()`s, once, at the top of `setup()` —
`senseChipsPowerOff()` in `sense.cpp`. It deliberately does **not** go in
the per-cycle sleep path: nothing ever turns these chips back on, so once
is enough. `setup()` is also the earliest the sketch can act, because
`initVariant()` has already run by then.

### Two traps for later

- `PIN_LSM6DS3TR_C_POWER` and `PIN_PDM_PWR` are defined by **all four**
  XIAO nRF52840 variant headers, Sense and non-Sense alike. **The define
  is not a Sense detector.** On a non-Sense board P1.08/P1.10 are
  unrouted and the writes are harmless no-ops.
- To use the IMU later: drive HIGH and wait **~3 ms**
  (`startup-delay-us` above) before addressing it. Arduino's
  `pinMode(OUTPUT)` selects standard drive, not the `S0H1` Zephyr uses.

### One thing still unverified

If the IMU's `Wire1` pull-ups (P0.07 / P0.27) are tied to a permanent 3V3
rail rather than to the switched `6D_PWR` net, grounding that net lets
current run from 3V3 through the pull-ups and the IMU's ESD diodes into
the grounded rail. Power-gated sensor designs normally put the pull-ups
on the switched net precisely to avoid this, and the XIAO very likely
does, but it has not been checked against the schematic. It would show up
as idle current going **up** after this change rather than down — worth
knowing before blaming the meter. [TBM]

With typical 4.7k–10k pull-ups the wrong case is ~250–550 µA *per line*,
both lines idling high — call it 0.5–1 mA. That is not a rounding error
against a ~10 µA budget; it is the same order of mistake as leaving QSPI
enabled.

**The test is wired into the firmware.** `sense.cpp` carries the full
procedure, and the comparison case is a build flag rather than a
hand-edit:

| Build | Rails | Boot log says |
|---|---|---|
| default | grounded | `supply rails GROUNDED` |
| `-DSENSE_CHIPS_POWER_OFF=0` | floating (old behaviour) | `supply rails FLOATING` |

Measure both on battery with USB unplugged. Lower in the default build is
the expected result. Higher means the pull-ups are on permanent 3V3.

If it does come out backwards, the answer is **not** reverting to
floating — in that topology the pull-ups parasitically power the IMU
through the same ESD diodes anyway, just at a degraded voltage. The
option to measure instead is driving the rail **HIGH**: the IMU is then
properly powered and sits in its register default, which is power-down,
while the pull-ups see roughly equal voltage at both ends and stop
conducting into the diodes. A few µA of a properly powered idle chip
beats a milliamp of diode current.

---

## 5. LFXO Is What Makes the Synchronized Schedule Affordable

`hardware-architecture.md` §18 and §22 flag clock drift and say the guard
interval "should be determined experimentally". Here is the arithmetic
that bounds it.

**The XIAO variant uses the 32.768 kHz crystal, not the RC oscillator:** [SRC]

```c
// variants/Seeed_XIAO_nRF52840_Sense/variant.h:9
#define USE_LFXO      // Board uses 32khz crystal for LF
//#define USE_LFRC    // Board uses RC for LF
```

The crystal is also **empirically proven present and running**: with
`USE_LFXO` the core selects `LFCLKSRC_SRC_Xtal` with no RC fallback, so an
unpopulated crystal would mean LFCLK never starts, RTC1 never ticks, and
`delay()` hangs. The 10 s sleep experiment reports ~10000 ms, so the LFXO
is live.

Why it matters more than the MCU sleep current — at a 60 s sync interval,
assuming a ~4 ms packet and CC1101 RX at ~16 mA:

| Clock | Relative drift, both ends | Drift over 60 s | RX window | Averaged radio cost |
|---|---:|---:|---:|---:|
| **LFXO** (±20 ppm) | 40 ppm | 2.4 ms | ~9 ms | **~2.4 µA** |
| LFRC (±250 ppm calibrated) | 500 ppm | 30 ms | ~64 ms | ~17 µA |

**The RC oscillator alone would blow the budget roughly twice over, while
the MCU sleep difference between the two is a fraction of a microamp.**
This confirms the principle already stated in §18 of the architecture
doc, with numbers: guard-window time is worth ~7× more than MCU sleep
optimization.

Scaling: drift is linear in the sync interval. At 5 min between syncs,
LFXO drift is 12 ms and the window ~28 ms. **Longer sync intervals save
wake-ups but widen every listening window** — there is an optimum, and it
should be computed once the packet length and bitrate are fixed. [TBM]

---

## 6. What the Board Can and Cannot Measure About Itself

### Voltage — yes, and essentially free

The SAADC has an internal input hard-wired to the chip's own VDD pin
(`SAADC_CH_PSELP_PSELP_VDD`), which on the XIAO **is** the 3V3 rail. No
divider, no pin consumed, no standing current. Exposed by the core as
`analogReadVDD()`.

Configuration used: 12-bit, internal 0.6 V reference, gain 1/6 → 3.6 V
full scale (the only gain that fits 3.3 V without clipping), 16×
oversampling. 3600/4096 = 0.879 mV per count.

Two non-obvious details, both handled in the firmware:

- `analogCalibrateOffset()` does **not** write `CH[0].CONFIG`; it
  calibrates against whatever is left in the registers [SRC:
  `wiring_analog_nRF52.c:287`]. A throwaway read must come first to put
  the intended gain and reference there.
- Offset drifts with temperature. Nordic recommends recalibrating after
  ~10 °C — relevant for an outdoor node. The firmware recalibrates using
  the die temperature it already reads.
- Seed `random()` from a floating pin **before** enabling oversampling —
  averaging is precisely what destroys the noise the seed depends on.

### The 3V3 reading is not a fuel gauge

The 3V3 pin is the **regulated** output of the buck. A buck holds its
output flat while its input falls, so this reads ~3300 mV for most of the
battery's life and then falls off a cliff. It is a **rail-health and
end-of-life detector**, not a state-of-charge gauge.

A real SoC reading needs the voltage *before* the regulator — a divider
on A0–A5, which needs external parts. (The XIAO's own P0.31 divider sits
on the unused BAT charger node and costs ~2 µA standing when enabled,
which is why `initVariant()` leaves `VBAT_ENABLE` HIGH [SRC:
`variant.cpp:60`]. Not useful to us.)

**The receiver deliberately does not fit one.** Its GPIO budget has no
pad to spare (`../hardware-architecture.md` §12), and a standalone
battery-monitor-and-alarm device clipped to the pack does the same job
independently of the firmware. So `analogReadVDD()` is all the receiver
knows about its own supply, and it is an end-of-life detector — treat it
as one.

Exception: the NiMH / 100 %-duty case in §1, where the rail does track
the battery.

### Current — no. Not possible.

**There is no way to measure supply current with on-board hardware.** It
needs a sense element in series with the supply and there is none: the
nRF52840 has no current-sense peripheral, and the XIAO carries no shunt,
no fuel-gauge IC (MAX17048 / LC709203F class) and no INA219-style
monitor. A chip cannot see its own supply current from the inside. Power
consumption follows from current, so it cannot be measured either.

**Charge accounting was tried and then deliberately removed.** The
firmware knows exactly how long it spends awake vs. asleep, so time × a
per-state current measured once on the bench would give running µAh,
average µA and projected pack life. It was implemented, then dropped: it
is an estimate wearing the costume of a reading, and the constants it
depends on can only come from a bench meter anyway. **The firmware
reports only what it actually measures.** Consumption gets measured with
a real instrument (Power Profiler Kit II, µCurrent, or a meter in series
with the 3V3 feed), not inferred on-chip. [TBM]

### Other free on-board metrics

- **Die temperature** — TEMP peripheral, ~0.25 °C resolution but only
  ±5 °C absolute. Housekeeping, not weather; the SHT45 does weather. Also
  drives the ADC recalibration decision.
- **Reset reason** — must be read via `readResetReason()`; the core
  latches and clears `POWER->RESETREAS` in `init()` before `setup()` runs
  [SRC: `wiring.c:37,72`]. **The valuable case is `RESETREAS == 0`, which
  means power-on _or brownout_.** Combined with min-VDD that is a solid
  battery-is-dying diagnosis.
- **USB power present** — `NRF_POWER->USBREGSTATUS`, VBUSDETECT bit.
- **Min/max VDD since boot** — the minimum catches droop when the CC1101
  hits ~30 mA on TX, which is how a too-weak supply announces itself
  before it browns the board out.

### Cost of the telemetry

Negligible, and worth stating so it is not re-litigated: one VDD reading
is a 16× burst at ~1.2 mA for well under 100 µs; one temperature reading
is ~36 µs. Once per cycle this averages to **single-digit nanoamps** —
four orders of magnitude under budget. The core disables the SAADC after
every conversion [SRC: `wiring_analog_nRF52.c:226`]. The only way this
becomes expensive is driving `NRF_SAADC` directly and leaving it enabled,
which costs ~1 mA continuously.

---

## 7. System Idle Budget

Firmware-controllable items are settled, and so is the display. The
regulator and the transmitters' sensors are not.

| Item | Idle | Tier |
|---|---:|---|
| **TLV62569-class buck, quiescent** | **35 µA** | [DS] |
| nRF52840, System ON + full RAM + RTC | 3.16 µA | [DS] |
| P25Q16H flash, deep power-down | 1.0 µA | [DS] |
| CC1101, power-down (`SPWD` strobe) | ~0.2 µA | [DS] |
| LSM6DS3TR-C IMU, rail grounded (§4) | 0 | — |
| MSM261D3526H1CPM mic, rail grounded (§4) | 0 | — |
| Waveshare 4.2" e-paper module, controller asleep | **~0** | [MSR] |
| SHT45 / BMP390 idle (transmitters) | small, unconfirmed | [TBM] |
| XIAO board leakage, back-fed 3V3 | ~0.4 µA | [MSR] |

**A regulator of that class is ~10× everything else combined**, so with
one fitted there is little value in measuring the rest precisely. With a
nanoamp part the remaining rows *are* the idle budget — and every row
below the regulator measures at or under its datasheet figure, so what
is left is essentially the MCU.

The three XIAO rows are confirmed together: MCU, flash and board leakage
measure **4.55 µA** back-fed at the 3V3 pin, against 4.16 µA predicted
from the two datasheet figures
([`power-entry-into-the-xiao.md`](power-entry-into-the-xiao.md)).

### The e-paper module sleeps on its own — no load switch needed

A carrier board of this kind is the usual suspect: controller deep sleep
plus level shifters and boost circuitry, often tens of µA with no power
gating, and not covered by the panel's own standby figure. **This one is
not.** With the module permanently powered and its controller in deep
sleep, the assembled receiver draws **4.38 µA** — below the 4.55 µA the
XIAO draws by itself, so the module contributes less than this setup can
resolve. [MSR] 2026-09-05,
[`rx-e-paper-and-cc1101-experiments.md`](rx-e-paper-and-cc1101-experiments.md)

**The generalisation is not "breakout boards are fine".**
[`breakout-boards-are-not-their-chips.md`](breakout-boards-are-not-their-chips.md)
is the opposite case: the SHT45 module really does draw ~190 µA around a
0.4 µW die. The difference is what the board can be *told* to shut down.
The SHT45's LDO and power LED answer to nothing; the e-paper's controller
has a deep-sleep command and takes the rest of the carrier board with it.
Look for the off switch before assuming there is none — and before
assuming there is one.

This is why the receiver has no load switch on that rail
(`../hardware-architecture.md` §11). Two obligations remain, and neither
is about current: the deep-sleep command at the end of every refresh,
which is a panel-handling rule, and a pull-down on RST so the panel is
held in reset whenever firmware is not driving that line.

### The part that will not sleep on its own

**The CC1101 needs an explicit `SPWD` strobe.** ~0.2 µA in power-down;
left idle after RX it is milliamps. It has no load switch
(`../hardware-architecture.md` §12), so sleeping it is a firmware
guarantee with the watchdog as the only backstop. **The MCU's own SPI
peripheral is a second, easily missed half of the same job**: `SPI` is
SPIM3, which keeps drawing current after being disabled unless
`SPI.end()` runs
([`cc1101-over-nrf52840-spi.md`](cc1101-over-nrf52840-spi.md) §1).

---

## 8. Measurement Practice

- **Measure on battery, USB unplugged.** On USB the numbers are
  meaningless: the USB peripheral stays powered and the host's
  per-millisecond start-of-frame packets keep waking the CPU, costing
  milliamps that swamp everything. The firmware prints a warning when it
  detects VBUS.
- **A bench supply is not a regulator.** It can sink current where a
  buck-boost cannot, so back-drive readings on a rail that something
  else is also driving are an artifact of the instrument, not of the
  board. [`power-entry-into-the-xiao.md`](power-entry-into-the-xiao.md)
  has the numbers and the series-Schottky workaround.
- **A sub-microamp difference between runs is not evidence of a saving.**
  The sleeping board measures **4.55 µA** bare and **4.38 µA** with the
  CC1101 and the e-paper module both attached and asleep — *lower* with
  more hardware on it, which is the wrong direction for the added parts
  to explain. Within one session the number is steadier than that:
  re-parking CS from low to high did not move it at all. So the spread
  lives between sessions, in the meter, the contacts and the cell
  voltage, and between firmwares in which pins are left floating, since
  one undriven input buffer is worth a few tenths of a microamp on its
  own. Read a sub-microamp improvement as *this costs nothing*, never as
  *this saves something*, and do not quote a single reading to three
  significant figures without the spread beside it.
- **Average current is what drains the pack, not sleep current.** The
  ~10 µA goal is about the sleeping state, but a short expensive wake-up
  can dominate a long cheap sleep. `averageCurrentUa()` reports the
  figure that actually matters.
- Not yet enabled, deliberately: the internal DC/DC (`NRF_POWER->DCDCEN`)
  needs the DCC/DEC4 inductors confirmed populated on the XIAO schematic
  first — setting it without them makes the supply unstable. It mostly
  helps the *active* current (roughly halves it), not sleep. [TBM]
- Not implemented: `POWER->POFCON`, the power-fail comparator —
  asynchronous brownout warning at a threshold selectable 1.7–3.0 V, no
  measurable current cost. Worth adding once there is something useful to
  do with the warning (park the radio, flush a reading to flash). It
  shares `POWER_CLOCK_IRQn` with the core and SoftDevice, so it needs
  careful hookup rather than a drop-in.

---

## 9. Framework Reference

Under `firmware/shared/`, the telemetry lives in `telemetry.{h,cpp}`, the QSPI
flash handling in `flash.{h,cpp}` and the Sense IMU/microphone rails in
`sense.{h,cpp}` — one copy, built into every firmware in the project.

Framework line references verified against
`framework-arduinoadafruitnrf52 @ 1.10101.0` as installed. Re-check after
any framework upgrade.

| What | Where |
|---|---|
| `analogReadVDD()` — reads chip VDD via SAADC | `cores/nRF5/wiring_analog_nRF52.c:282` |
| SAADC disabled after every conversion | `cores/nRF5/wiring_analog_nRF52.c:226` |
| `analogCalibrateOffset()` — does not set CH config | `cores/nRF5/wiring_analog_nRF52.c:287` |
| `readCPUTemperature()` — handles SoftDevice, stops TEMP | `cores/nRF5/wiring.c:159` |
| `readResetReason()` — latched RESETREAS accessor | `cores/nRF5/wiring.c:37,72` |
| Anomaly 122 workaround | `nordic/nrfx/hal/nrf_qspi.h:669` |
| `nrfx_qspi_init()` — activates, then waits for READY (§3c) | `nordic/nrfx/drivers/src/nrfx_qspi.c:156,160` |
| `readCommand()` — leaves the buffer untouched on failure (§3c) | `Adafruit SPIFlash: qspi/Adafruit_FlashTransport_QSPI_NRF.cpp:141` |
| `USE_LFXO` for this board | `variants/Seeed_XIAO_nRF52840_Sense/variant.h:9` |
| VBAT divider left disabled at boot | `variants/Seeed_XIAO_nRF52840_Sense/variant.cpp:60` |
| `initVariant()` — never touches the IMU/mic power pins | `variants/Seeed_XIAO_nRF52840_Sense/variant.cpp:58` |
| Mic power pin HIGH = on, LOW = off | `libraries/PDM/src/PDM.cpp:132,165` |
| `PIN_LSM6DS3TR_C_POWER` / `PIN_PDM_PWR` defined on **all four** variants | `variants/*/variant.h` |
| Float printf enabled (`-u _printf_float`) | platform link flags — `%f` works |

---

## 10. Open Items

- [ ] Source a buck-boost regulator. Mandatory for the receiver on
      voltage range alone; for the transmitters the choice sets ~80 % of
      the budget (hardware-architecture.md §16.5).
- [ ] Measure the **Adafruit SHT45 module's** standby current with its
      rail up. Schematic arithmetic says ~130–190 µA, from an LDO and a
      power LED
      ([`breakout-boards-are-not-their-chips.md`](breakout-boards-are-not-their-chips.md)).
      Rail gating is decided regardless; this confirms the size of what
      the switch is removing.
- [ ] Measure Waveshare BMP390 module standby, on the same terms, when
      the indoor unit is built.
- [ ] Check every other module for a power LED and an onboard regulator —
      CC1101 boards and whichever regulator breakout is sourced. One LED
      is 200× the radio's sleep current.
- [ ] Confirm DCC/DEC4 inductors on the XIAO schematic, then evaluate
      `DCDCEN` for the awake portion.
- [ ] Compute the optimal sync interval once packet length and bitrate
      are fixed (§5 trade-off).
- [ ] Measure idle current before/after grounding P1.08 and P1.10, to put
      a number on what the floating Sense rails were costing (§4).
- [ ] Confirm the `Wire1` pull-ups sit on the switched `6D_PWR` net, not
      on permanent 3V3 (§4). If they do not, grounding the rail *raises*
      idle current by ~0.5–1 mA. Run the A/B in §4 (default build vs
      `-DSENSE_CHIPS_POWER_OFF=0`) — no schematic needed, the meter
      answers it directly.

---

## Sources

- [nRF52840 SoC Product Brief v3.0](https://www.mouser.com/datasheet/2/297/nrf52840_soc_v3_0-2942478.pdf)
- [nRF52840 Product Specification v1.5](https://files.seeedstudio.com/wiki/XIAO-BLE/nrf52840_datasheet.pdf)
- [Nordic errata 122 — QSPI uses current after being disabled](https://docs.nordicsemi.com/bundle/errata_nRF52840_EngB/page/ERR/nRF52840/EngineeringB/latest/anomaly_840_122.html)
- [Zephyr anomaly 122 workaround PR (630 µA → 10 µA)](https://github.com/zephyrproject-rtos/zephyr/pull/34405)
- [Puya P25Q16H datasheet](https://files.seeedstudio.com/wiki/github_weiruanexample/Flash_P25Q16H-UXH-IR_Datasheet.pdf)
- [TI TLV62569 datasheet](https://www.ti.com/lit/ds/symlink/tlv62569.pdf)
- [Seeed forum — realistic XIAO nRF52840 sleep currents](https://forum.seeedstudio.com/t/realistic-expectations-of-sleep-currents-on-xiao-nrf52840-help/294652)
- [Zephyr `xiao_ble_nrf52840_sense.dts` — IMU/mic regulator nodes, the ACTIVE_HIGH + S0H1 evidence](https://github.com/zephyrproject-rtos/zephyr/blob/main/boards/seeed/xiao_ble/xiao_ble_nrf52840_sense.dts)
- [ST LSM6DS3TR-C datasheet](https://www.st.com/resource/en/datasheet/lsm6ds3tr-c.pdf)
