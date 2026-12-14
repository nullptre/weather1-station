# Proposal

## Why

Both outdoor transmitters send unit ID 0 on the same interval, because nothing yet tells
one from the other (`_spec/hardware-architecture.md` §20, "How a Transmitter Learns Which
Unit It Is — Unresolved"). The receiver cannot keep two units apart that way, and two units
on one interval can sit on top of each other indefinitely (§19, "Transmission Intervals").
Identity has to be settled before a unit is sealed into its enclosure, and the user has
chosen how (2026-12-14).

## What Changes

- A unit table in `firmware/shared/` lists every transmitter, one row each: its name, its
  output power, and whether it is built. Outdoor 1, Outdoor 2 and the indoor unit are
  rows 0, 1 and 2, and the indoor row is marked not built. Every firmware compiles the
  same table, so the receiver knows every unit from the same definition the transmitters
  use.
- A unit's ID is its row's index. Rows are only ever appended, so an ID never changes.
- A unit's interval is the shared cycle interval plus one second per unit ID: 300, 301
  and 302 s in service, and 30, 31 and 32 s on the bench while `CYCLE_INTERVAL_S` is 30.
- The transmitter source holds one constant, the unit index. The user sets it before each
  upload: 0, build and flash the first unit; 1, build and flash the second. A build whose
  index has no row in the table fails.
- The transmitter's boot log names its unit, so a board flashed with the wrong index is
  caught at the serial monitor right after the upload.
- Every row's output power stays at 0 dBm, as today.
- `_spec/` settles §20 and states the table, the append-only rule and the reasons for this
  choice over the factory `DEVICEID`, a strap pad and USB-C commissioning. The notes that
  still call identity open, reserve D0 for a strap, or plan a separate compile-time
  switch for the indoor unit are brought in line.

Out of scope: raising the outdoor rows to +10 dBm before the units go outside (a one-field
edit per row when that is decided), the production receiver's use of the table
(`firmware/rx/` does not exist yet), and showing unit names on `experiments-rx`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `tx-cycle`: "One unit configuration", which gives every unit ID 0, the shared interval
  and 0 dBm, is replaced by "Unit configuration from the unit table", which takes them
  from the transmitter's own row. Two requirements go with it: "A unit index with no
  row fails the build" and "The boot log names the unit".

## Impact

- `firmware/shared/units.h`: new, the unit table.
- `firmware/tx/unit_config.h`: reduced to the unit index the user sets before each upload.
- `firmware/tx/cycle.cpp`, `firmware/tx/main.cpp`: read the unit's row; the boot log
  names the unit.
- `firmware/experiments-rx/src/main.cpp`: its window check is held against the slowest
  unit's interval rather than the shared one. Behaviour is unchanged, since the 25 s
  window already reaches past 32 s.
- `test/test_cycle/test_cycle.cpp`: the unit-0 test becomes a test of the unit the index
  selects.
- `_spec/hardware-architecture.md` (header callouts, §2, §8, §19, §20, §23),
  `_spec/transmitter-wiring.md` (D0, Open Items), `_spec/arrival-tracking.md` (What Each End
  Stores, What This Design Gives Up, Open Items), `_spec/devices.md` (Sensor Placement,
  §2).
- Every transmitter has to be reflashed once, each with its own index.
- The packet layout is unchanged; `radio-packet` already carries the unit ID byte.
