# Proposal

## Why

On the receiver's panel the table and the counters start right under the rule and spread
across the full width, with 63 px left blank at the bottom, so the panel has no room for
anything new. The user wants that room under the rule, for data to be added later. The
table's columns are spaced for the largest value each C type could carry, not for the
values the hardware can produce, so they can be packed.

## What Changes

- The large reading and the rule under it stay where they are. The user set the
  reading's size aside for now on 2026-12-14.
- The table and the counters line move to the bottom of the panel. The counters' ink ends
  11 px above the bottom edge, matching the side margins, and the table sits directly
  above them. The blank line now kept for the unbuilt Indoor unit goes: when Indoor is
  built, the table grows upward by one row.
- The space between the rule and the table is left empty: full width, about 89 px tall
  with two transmitters built and 67 px with all three. What goes there is a later change.
- The table's columns are packed. Each is as wide as the widest value it can really show,
  with one space between columns, so a marked row at its widest is 36 columns instead
  of 42.
  - The hardware bounds three of them: the pack voltage to about 7.2 V, the RSSI to
    −138…−11 dBm and the temperature to −45.0…130.0 °C.
  - The packet number and the receiver's uptime share a column of 8 characters, up to
    `999d 23h` of uptime. The age holds 5, up to `999 d`.
  - A value past its cap shifts only its own row to the right.
- The packed table is pushed against the right margin. The user chose this on 2026-12-14
  over keeping the labels at the left margin.
- The counters line is right-aligned to the same margin. Its counts lose their padding and
  its three groups are two spaces apart. At today's counts it is narrower than the table,
  and at its caps of 7, 5 and 5 digits it fills the panel's 42 columns.

Out of scope: the large reading, what fills the free space, the table's and counters'
contents (the same values, labels and marker), and the refresh schedule.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `rx-display`: a requirement is added that places the table and the counters at the
  bottom of the panel, packed and against the right margin, with the space under the rule
  left empty.

## Impact

- `firmware/rx/scene.cpp`, `scene.h`: the table's column format narrows to the new widths
  and the counters' format drops its padding. The comments giving the widest values change
  with them. `scene.h` gains the table's width in columns beside `SCENE_COLUMNS`.
- `firmware/rx/display.cpp`: the table's and counters' positions are computed up from the
  bottom edge and from the number of rows, and each line's x from the right margin. A
  `static_assert` keeps the table clear of the rule with every unit built.
- `test/test_scene/test_scene.cpp`: the strings it pins change, and its widest-values test
  moves from the C types' limits to the new caps.
- `_spec/receiver-display.md`: "The Diagnostics Table" gains why the columns are sized to
  the values the hardware produces, and where the table and the counters sit.
- Builds and tests: only `rx` and `native` compile `firmware/rx`. The `rx` build must
  pass, and so must `pio test -e native`. The layout is checked on the bench
  (`_spec/hardware-architecture.md` §21, "Host Tests Check the Logic, the Bench Checks the
  Hardware").
