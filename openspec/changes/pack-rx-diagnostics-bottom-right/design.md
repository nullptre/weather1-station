# Design

## Context

See proposal.md for why. What exists:

- **`firmware/rx/scene.cpp`** composes every line as a string. The table's columns are
  `"%-3s%6s%6s%10s%8s"`, then `"%7s"` for a transmitter's °C and `" <"` for the marker.
  The counters are `"heard %-7lu missed %-6lu CRC bad %lu"`. Both are sized so that the
  C types' limits fill exactly `SCENE_COLUMNS`, 42.
- **`test/test_scene/test_scene.cpp`** pins those strings. Its widest-values test feeds
  the types' limits (65535 mV, −327.68 °C, 4294967295 s) and checks that a marked row
  and the counters are exactly 42 columns.
- **`firmware/rx/display.cpp`** places the lines from the top down. `RULE_Y` follows the
  reading row, `TABLE_Y` the rule, and `COUNTERS_Y` keeps a line for every unit in
  `UNITS`, built or not. A `static_assert` checks that the counters fit with every unit
  built. Every line starts at `MARGIN_X`, 11 px.
- **The text font** advances every character 9 px (`FONT_TEXT` has no advance table), so
  a line's width is its length times `FONT_WIDTH`. Its cell is 16 rows and its ink ends
  on row 14.
- **`drawBlackPixel()`** in `epaper.cpp` drops any pixel outside the panel, so a line that
  runs past the edge loses pixels, not memory.
- Only `rx` and `native` compile `firmware/rx`, and `native` does not compile
  `display.cpp`.

The requirements are in `specs/rx-display`. Their reasoning goes into
`_spec/receiver-display.md` under "The Diagnostics Table", written by task 1. This
document covers only how the change builds them.

## Goals / Non-Goals

**Goals:**
- Every width and position is derived from one constant or from the strings themselves,
  and a wrong constant fails the build or a host test instead of drawing a misplaced line.

**Non-Goals:**
- No change to the reading row, the rule or their positions.
- No change to what any line says. Only its spacing and its place change.
- No host test of positions. The native env does not compile `display.cpp`, and the
  placement is arithmetic that the bench shows at a glance
  (`_spec/hardware-architecture.md` §21).

## Decisions

**The column widths become `"%-3s%5s%5s%9s%6s"` and `"%6s"`.** Each field is its widest
value plus one space:

| Column | Widest value | Field |
|---|---|---|
| V | `7.20` | 5 |
| dBm | `-138` | 5 |
| packet / uptime | `99999999` / `999d 23h` | 9 |
| age / USB | `999 d` | 6 |
| °C | `-45.0` | 6 |

A marked row is then 3 + 5 + 5 + 9 + 6 + 6 + 2 = 36 columns.

**The table's width is a constant beside `SCENE_COLUMNS`, checked by the host test.**
`scene.h` gains `SCENE_TABLE_COLUMNS = 36`. `display.cpp` derives the table's x from it.
The widest-values test asserts that a marked row at the caps is exactly that long. The
constant restates what the format strings already imply, so the test is what makes a
drift between them loud.

- *Alternative: compute the width from the format at compile time.* A `printf` format
  cannot be measured in a `constexpr`, and splitting it into width constants would turn
  one readable format string into six names for a single use.

**The table shares one left edge, `TABLE_X`.** `TABLE_X = EPAPER_WIDTH − MARGIN_X −
SCENE_TABLE_COLUMNS × FONT_WIDTH`, which is 65 px. The header and every row start there.

- *Alternative: right-align each row on its own.* The rows differ in length: the
  receiver's has no °C column, and only one row has the marker. Right-aligning each row
  would misalign the columns.

**The counters are right-aligned by their length.** They are drawn at
`EPAPER_WIDTH − MARGIN_X − strlen × FONT_WIDTH`. `snprintf` already caps the line at
`SCENE_COLUMNS`, and the existing `static_assert` keeps 42 columns between the margins,
so x never falls below `MARGIN_X`. Past the caps, the line's tail is cut at 42 columns.
That needs 100 000 missed windows, by which point the link is broken anyway.

- *Alternative: start the counters at `TABLE_X`.* At its caps the line is 42 columns,
  wider than the table, so it would run off the panel.

**The layout is computed up from the bottom.**
- `COUNTERS_Y = EPAPER_HEIGHT − MARGIN_X − (FONT_HEIGHT − 1)` puts the counters' ink 11 px
  above the bottom edge, matching the sides. That is 274.
- The header's y comes from the rows the scene actually has:
  `COUNTERS_Y − LEADING − (text.rows + 1) × PITCH`. That keeps today's spacing: one
  `PITCH` between table lines, and `PITCH + LEADING` from the last row to the counters.
  The header is at 180 with two units built and 158 with three.
- A `static_assert` requires that with every unit in `UNITS` built, the header stays at
  least `RULE_Y + 2 + 14` (today's gap under the rule). Adding a fourth unit then fails
  the build instead of drawing into the rule.

- *Alternative: count the built units at compile time.* `UNITS` is `static const`, not
  `constexpr`, so it would need restructuring. `text.rows` already holds the count when
  the lines are drawn.
- *Alternative: keep a line for every unit, as `COUNTERS_Y` does today.* That leaves the
  blank line between the table and the counters that the photo shows. Kept as free space
  under the rule, the same 22 px is usable.

**The host tests move from the types' limits to the caps.** The widest-values test feeds
7200 mV, −138 dBm, sequence 99999999, an age of 999 days, −45.00 °C, an uptime of
999 days 23 h, and counts of 9999999, 99999 and 99999. It asserts the strings, a marked
row of exactly `SCENE_TABLE_COLUMNS`, and counters of exactly `SCENE_COLUMNS`. A new test
covers the spec's "A value wider than its column": a ten-digit sequence takes the space
before it and shifts only the rest of its own row.

- *Alternative: keep the types'-limits test alongside.* Those values cannot come from the
  hardware, `snprintf`'s cap already bounds every line, and the pixel clip bounds the
  drawing. A second test would pin strings nobody will see.

## Risks / Trade-offs

- **One space between columns may run values together at their widest**, e.g.
  `7.20 -138 99999999`. → Typical values leave wider gaps, since `-62` sits in a 5-wide
  field. The bench shows typical rows (task 4). The widest row's string is pinned by the
  host test and can be read there.
- **The free space shrinks when the Indoor unit is built**, from about 89 px to 67 px.
  → `_spec/receiver-display.md` states the 67 px case as the space a later change can
  count on.
- **A row past its caps can run off the right edge.** → The pixels are clipped at the
  panel's edge. No value the hardware produces gets there in under about 27 years of
  uptime.

## Migration Plan

Reflash the receiver with the `rx` build. There is no state to migrate. To roll back,
revert the change and reflash.
