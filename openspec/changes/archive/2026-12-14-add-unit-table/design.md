# Design

## Context

Everything a transmitter knows about which unit it is sits in one struct,
`UnitConfig` in `firmware/tx/unit_config.h`, with a single instance: unit ID 0,
`CYCLE_INTERVAL_S`, `CC1101_PATABLE_0DBM`. `cycle.cpp` reads the unit ID into each packet,
`main.cpp` reads the output power, the interval for the schedule and the watchdog, and the
three for the boot summary line. `test/test_cycle/test_cycle.cpp` pins all three values in
`test_every_unit_is_unit_0_on_the_shared_interval_at_0_dbm` and derives its interval from
the struct.

`CYCLE_INTERVAL_S` lives in `firmware/shared/interval.h`, 30 s on the bench until the user
switches it to 300. `experiments-rx` sizes its sleep and listening window against it with
two `static_assert`s. After a packet it listens from about 10.3 s to 35.3 s, so a unit at
31 or 32 s still lands inside the window.

Nothing in `firmware/tx/` touches D0. The strap it is reserved for exists only in
`_spec/`.

## Goals / Non-Goals

**Goals:**
- The table is the one place a unit's characteristics are written. Firmware reads them
  from it, and `_spec/` names it rather than repeating its values.
- A board flashed with the wrong index shows it in the first boot log line anyone reads.
- Host tests pass whatever index the user has left set.

**Non-Goals:**
- No receiver logic reads the table beyond `experiments-rx`'s compile-time window check.
- No per-unit PlatformIO environments. The user sets the index in source (see Decisions).
- No output-power change. Every row carries today's 0 dBm.

## Decisions

**Identity is a unit index set in the transmitter source, selecting a row of a table every
firmware compiles.** The user chose this on 2026-12-14 over the three other options in
`_spec/hardware-architecture.md` §20. It also beat per-unit PlatformIO environments passing
`-DUNIT_ID=n`, which keep the source tree untouched between uploads at the cost of an env
per unit. The user preferred one constant they edit before each upload. The lasting
reasoning, including why the factory `DEVICEID`, a strap pad and USB-C commissioning lose,
goes into §20 as part of this change (task 1.1).

**The table is `firmware/shared/units.h`, header-only.** It holds a `Unit` struct (name,
`patable0`, `built`), a `static const Unit UNITS[]` with rows for Outdoor 1, Outdoor 2 and
Indoor, and `UNIT_COUNT` computed from the array's size. Header-only `static const` follows
`packet.h`. It also puts the count where a `static_assert` in any firmware can reach it.
- *Alternative: an `extern` array defined in `units.cpp`.* Rejected: the transmitter's
  range check on its index needs the count at compile time.
- *Alternative: an explicit ID column.* Rejected: two numbers per row that must agree. The
  index is the ID, and the rule that keeps it stable is that rows are only appended. A
  comment above the array states that rule and points to §20.

**A unit's interval is derived, not stored: `CYCLE_INTERVAL_S` plus its unit ID, in
seconds**, from a `constexpr` function beside the table. That gives 300/301/302 s in
service, 30/31/32 s on the bench, and the bench switch stays one constant. Distinct
intervals, which §19 "Transmission Intervals" depends on, then hold by construction for
any number of rows.
- *Alternative: an interval column holding `CYCLE_INTERVAL_S + k`.* Rejected: one more
  value per row to keep distinct by hand, with the same result for every row the system
  has. Revisit only if a unit ever needs an interval off that pattern.

**The `built` flag is the receiver's compile-time switch that §19 plans for the indoor
unit, kept in the unit's row.** The indoor unit's reservation (its row, so its ID and
interval) and its absence are recorded in one place. No firmware reads the flag in this
change. The production receiver will, to avoid expecting a unit that is absent by design
(`_spec/arrival-tracking.md`, "Failure Modes That Must Be Handled", acquisition storm).

**The transmitter's index is `UNIT_ID` in `firmware/tx/unit_config.h`, committed as 0,
with `static_assert(UNIT_ID < UNIT_COUNT, ...)`.** `UnitConfig` and `UNIT_CONFIG` go.
`cycle.cpp` writes `UNIT_ID` into the packet, and `main.cpp` takes the power from
`UNITS[UNIT_ID]` and the interval from the derived function. A clean checkout builds unit
0, and host tests run against a known row. The user edits the constant to flash another
unit and sets it back to 0 afterwards; the edit is never committed.

**The boot summary line names the unit**, for example `Unit 1 (Outdoor 2), every 31 s,
...`. That line is already printed and already read after an upload. Adding the name turns
it into the check that the right index went onto the board.

**Host tests follow `UNIT_ID`, whatever it is.** The unit-0 test becomes one that checks
the transmitted unit ID byte is `UNIT_ID`, consecutive deadlines are the derived interval
apart, and the power is that row's. The test file's `INTERVAL` and the watchdog check use
the derived interval. The "no row" scenario is a build failure, checked by building with
`UNIT_ID` set to 3, not by a host test.

**`experiments-rx` holds its window check against the slowest unit.** The assert that the
window reaches past the next packet uses the interval of row `UNIT_COUNT - 1`, the slowest
row whether built or not. The assert that the sleep ends before the next packet uses row 0,
the fastest, which equals `CYCLE_INTERVAL_S`. The built firmware is unchanged.

## Risks / Trade-offs

- [The wrong index is flashed and two units share an ID, so the receiver merges their
  streams] → The boot log names the unit. The bench tasks read it after each upload, and
  so should every later upload.
- [The two boards are identical, so which one is unit 0 lives only in its flash] → Label
  each board, and later each enclosure, with its unit number when it is first flashed.
- [A row is reordered or deleted and a unit is renumbered] → The append-only rule sits in
  a comment above the array and in §20. A retired unit's row stays in place.
- [`UNIT_ID` is committed at a value other than 0] → Nothing breaks: builds and tests
  follow it. Only a clean checkout's default unit changes, and `git diff` shows the edit
  before a commit.
- [`experiments-rx` with both outdoor units powered hears whichever lands first in each
  window] → It is a one-transmitter scratch firmware. The bench check powers one unit at a
  time.

## Migration Plan

Build and run host tests on the Mac. Then the user flashes the units: `UNIT_ID` 0 onto the
first outdoor board, 1 onto the second, then back to 0, following the bench tasks. (The
user uploads and resets boards; nothing here uploads on its own.) `experiments-rx` needs no
reflash. Rollback is reverting the change's commits and reflashing both transmitters,
which then return to unit ID 0 on the shared interval.
