# Design

## Context

`setup()` in `firmware/tx/main.cpp` drives the three LED channels HIGH (dark, since they
are active LOW) as its second step and never touches them again. The only LED code in
the tree is `telemetryVisualizeLed()` in `firmware/shared/telemetry.cpp`, a rail-voltage
blinker that exists only at `CFG_DEBUG=1` and is called only by `experiments-rx`.

The pack is read through a 1:2 divider of two 4.7 MΩ resistors with 100 nF on the tap.
`packBegin()` reads it early in `setup()` for the boot log. On a freshly connected pack
that reading can still be on the capacitor's charging curve (τ ≈ 0.235 s, `pack.cpp`).

D(0) is taken at the first `scheduleWaitDeadline()` in `loop()`, after `setup()` returns
(`schedule.cpp`). So anything added to the end of `setup()` moves the first packet later
in absolute time but changes neither the period nor the offset.

## Goals / Non-Goals

**Goals:**
- The indication runs at `CFG_DEBUG=0` as well as 1. It is production behavior, not
  a debug output.
- The verdict comes from a reading taken late enough to be trusted on a freshly connected
  pack, without adding a wait of its own.

**Non-Goals:**
- No change to `telemetryVisualizeLed()` or to `experiments-rx`.
- No host test. The verdict is a single comparison and the rest is GPIO timing, which is
  checked on the bench (`_spec/hardware-architecture.md` §21, "Host Tests Check the Logic,
  the Bench Checks the Hardware").

## Decisions

**The indication is a static function in `main.cpp`, called once at the end of
`setup()`.** It runs after `cc1101Begin()`, `sht45Begin()` and `cycleBegin()`, so green
means every part has been brought up. It runs before the boot summary `printf`,
`watchdogStart()` and `scheduleStart()`, so the summary's "first packet now" stays true
and the watchdog starts at the same point relative to the schedule as today.
- *Alternative: a `firmware/tx/indicator.{h,cpp}` module.* Rejected: it would have one
  caller and about twenty lines, and `main.cpp` already owns the LED pins.
- *Alternative: reuse `telemetryVisualizeLed()` or its `ledChannel()` helper.* Rejected:
  both are compiled out at `CFG_DEBUG=0` on purpose, and `ledChannel()` is file-static
  and one `digitalWrite()` long.
- Channels are switched with `digitalWrite()`, never `analogWrite()`, which leaves the PWM
  peripheral running (`_spec/lessons-learned/power-budget-and-onboard-telemetry.md` §2).

**The low-pack threshold is `PACK_LOW_BELOW_MV = 3200` in `pack.h`, beside
`PACK_ABSENT_BELOW_MV`.** The verdict is the single comparison `pack_mv <
PACK_LOW_BELOW_MV`. A reading under 1000 mV (no pack, no divider) falls under it too and
shows red, which is what the "No pack reading" scenario requires. Blue therefore always
means "a pack was read and is good".
- *Alternative: a third indication for "no reading"*, for example green alone. Rejected
  for now, because it adds a branch and a third signal to remember. If red on a USB-only
  bench boot turns out to be a nuisance, this is the decision to revisit.

**The verdict reading is a fresh `packReadMillivolts()` taken after the green flash and
the pause, immediately before the verdict flash.** By then at least 800 ms have passed
since the pack was connected, plus however long boot took, which is ≥ 3.4 τ: the reading
is within 3.3 % of the settled voltage. A 4300 mV pack reads at least 4160 mV. Only a
pack settling between 3200 and about 3310 mV can read under the threshold on a cold
connect, and such a pack is at the threshold anyway. The lasting reason goes into
`_spec/transmitter-wiring.md`, "Pack Voltage Sense", as part of this change.
- *Alternative: reuse `packBegin()`'s reading.* Rejected: it is the earliest read in
  `setup()`, so it is the one most likely to be taken before the capacitor has charged.
- *Alternative: also wait until `millis()` passes about 1.2 s (5 τ).* Rejected: the
  indication's own 800 ms already bounds the error to a band around the threshold, and a
  floor would add a constant and a wait to remove a misreading nobody can act on.

**One boot-log line gives the verdict reading and the verdict**, printed between reading
it and flashing it. The bench check needs it to compare the reading against the
`packBegin()` line and the first packet's pack voltage. Nothing is being timed at boot, so
printing here cannot move a transmit instant.

**Timings are the user's figures where given and assumptions where not.** Green and blue
are 300 ms and red is 6 × 150 ms, as requested. The 500 ms pause and the 150 ms dark gaps
between red flashes are assumptions: the pause is longer than the gaps so that the
"booted" flash and the verdict read as two separate events. All of them are constants in
`main.cpp`.

## Risks / Trade-offs

- [A pack settling just above 3.2 V can show red on a cold connect] → Accepted (see the
  settle decision). A warm reset of the same pack, such as an upload, reads it settled.
- [Red on USB with no pack connected] → Intended: no pack is no pack to trust. Revisit
  as a third indication if it proves a nuisance.
- [One threshold for both chemistries the pack may use, lithium primary or NiMH
  (`_spec/devices.md`, "Power Supply")] → 3.2 V is the user's chosen figure. The unit
  keeps running well below it, down to the regulator's 1.8 V minimum input
  (`_spec/hardware-architecture.md` §16.2), so red asks for fresh cells and is not a
  failure. The threshold is one constant to retune.
- [Boot is ~1.1 s longer with a good pack and ~2.5 s longer with a low one] → No effect
  downstream: D(0) is taken when boot ends, and a rebooted transmitter is re-acquired
  whatever its new phase (`_spec/arrival-tracking.md`, "Acquisition").
- [A watchdog reset in the field flashes the LED with nobody watching] → Cost bounded by
  a few seconds of lit LED, once per reset, which is nothing against the budget in
  `_spec/hardware-architecture.md` §16.4.

## Migration Plan

Build and host tests on the Mac, then the user uploads and runs the bench checks in
`tasks.md` (the board is only ever uploaded or reset by the user). Rollback is reverting
the change's commits: nothing persists on the device and the packet format is untouched.
