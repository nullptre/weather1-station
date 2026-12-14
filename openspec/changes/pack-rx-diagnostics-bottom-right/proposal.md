# Proposal

## Why

On the receiver's panel the table and the counters start right under the rule and spread
across the full width, with 63 px left blank at the bottom. Apart from its numbers, every
refresh looks like the last. The user wants room under the reading for data to be added
later, and a background that makes every refresh look unique. The table's columns are
spaced for the largest value each C type could carry, not for the values the hardware can
produce, so they can be packed.

## What Changes

- The large reading stays as it is. The user set its size aside for now on 2026-12-14.
- The rule under the reading goes. The boxes around the text (below) separate the parts.
- The table and the counters line move to the bottom of the panel. The counters' ink ends
  11 px above the bottom edge, matching the side margins, and the table sits directly
  above them. The blank line now kept for the unbuilt Indoor unit goes: when Indoor is
  built, the table grows upward by one row.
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
- A random pattern fills the whole panel as its background, drawn before anything else.
  The user chose it on 2026-12-14 from rendered previews.
  - It is a Truchet tiling in 1 px lines.
  - Each refresh draws its parameters at random: the cell size, 18–36 px; one joining
    shape used in every cell; and the grid's offset.
  - The shape is one of three families: a jagged line through 1–3 random points, a
    superellipse quarter, or a Bezier curve.
  - Each cell also chooses at random which of its two pairs of opposite corners the shape
    joins.
- Every piece of text sits on a blank box that reaches 4 px past it, without a frame:
  - each reading value with its unit, starting at its first character, so a field's blank
    cells show the pattern;
  - the table;
  - the counters line.
- The alternating background still flips the whole panel, pattern included.

Out of scope: the large reading's size and font, data in the space under the reading, the
table's and counters' contents (the same values, labels and marker), and the refresh
schedule.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `rx-display`: requirements are added for:
  - the table and the counters at the bottom, packed and against the right margin;
  - the random background pattern and its joining shape;
  - the blank boxes the text sits on.

## Impact

- `firmware/rx/pattern.cpp`, `pattern.h` (new): turn a 32-bit seed into the pattern
  (cell size, shape and grid offset) and hand its line segments to a callback. The module
  is pure, so the host tests check it.
- `firmware/shared/epaper.cpp`, `epaper.h`: gain a line drawn in black and a rectangle
  cleared to white. Every board env compiles `firmware/shared/`, so `tx` and
  `experiments-rx` must keep building.
- `firmware/rx/display.cpp`:
  - draws the pattern, then the boxes, then the text;
  - drops the rule;
  - lays out the table and the counters up from the bottom and against the right margin;
  - takes each refresh's seed from the nRF52840's hardware random number generator.
- `firmware/rx/scene.cpp`, `scene.h`: the table's column format narrows to the new widths
  and the counters' format drops its padding. `scene.h` gains the table's width in columns
  beside `SCENE_COLUMNS`.
- `test/test_scene/test_scene.cpp`: the strings it pins change, and its widest-values test
  moves from the C types' limits to the new caps. `test/test_pattern/` (new) checks the
  pattern module.
- `platformio.ini`: the `native` env compiles `firmware/rx/pattern.cpp`.
- `_spec/receiver-display.md`:
  - "The Diagnostics Table" gains where the table and the counters sit, and why the
    columns are sized to the values the hardware produces.
  - A new section gives the reasoning for the background pattern and the boxes.
  - The opening no longer describes a rule.
- Builds and tests: `rx`, `tx` and `experiments-rx` must build, and `pio test -e native`
  must pass. The panel itself is checked on the bench (`_spec/hardware-architecture.md`
  §21, "Host Tests Check the Logic, the Bench Checks the Hardware").
