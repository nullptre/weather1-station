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
- **`firmware/rx/display.cpp`** places the lines from the top down:
  - `RULE_Y` follows the reading row and `TABLE_Y` the rule.
  - `COUNTERS_Y` keeps a line for every unit in `UNITS`, built or not, and a
    `static_assert` checks that the counters fit with every unit built.
  - Every line starts at `MARGIN_X`, 11 px.
  - The reading's fields are right-aligned, so `°C` always ends at `TEMPERATURE_END` and
    `%` at the right margin.
- **`firmware/shared/epaper`** draws into a 1-bit frame:
  - `epaperClear()` whitens it, `epaperFillRect()` fills black, and `epaperDrawText()`
    sets only black pixels.
  - Nothing draws a line or clears a rectangle to white.
  - `drawBlackPixel()` drops any pixel outside the panel, so whatever runs past the edge
    loses pixels, not memory.
- **The text font** advances every character 9 px (`FONT_TEXT` has no advance table), so
  a line's width is its length times `FONT_WIDTH`. Its cell is 16 rows and its ink ends
  on row 14.
- **No code in `firmware/` brings up the SoftDevice**: there is no `Bluefruit` and no
  `sd_` call. That leaves the nRF52840's `RNG` peripheral free to read directly. The MCU
  is a Cortex-M4F, so single-precision float costs little.
- **Builds:** only `rx` and `native` compile `firmware/rx`, and `native` compiles neither
  `display.cpp` nor `epaper.cpp`. Every board env compiles `firmware/shared/`.

The requirements are in `specs/rx-display`. Their reasoning goes into
`_spec/receiver-display.md`, in "The Diagnostics Table" and a new section "The Background
Pattern", written by task 1. This document covers only how the change builds them.

## Goals / Non-Goals

**Goals:**
- Every width and position is derived from one constant or from the strings themselves. A
  wrong constant fails the build or a host test instead of drawing a misplaced line.
- The pattern is a pure function of its seed, so the host tests check its rules over
  thousands of seeds, including that its lines join across cells.

**Non-Goals:**
- No change to the reading row's font, size or position.
- No change to what any line of text says. Only its spacing and its place change.
- No host test of pixel positions. The native env compiles neither `display.cpp` nor
  `epaper.cpp`. A misplaced box or line would show the next time anyone looks at the
  panel, and its fix is a small follow-up change.

## Decisions

### The table and the counters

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
- A `static_assert` requires that with every unit in `UNITS` built, the table's box stays
  at least 14 px below the reading's boxes. Adding units until it would not fails the
  build instead of drawing the table into the reading.

- *Alternative: count the built units at compile time.* `UNITS` is `static const`, not
  `constexpr`, so it would need restructuring. `text.rows` already holds the count when
  the lines are drawn.
- *Alternative: keep a line for every unit, as `COUNTERS_Y` does today.* That leaves a
  blank line between the table and the counters, which the photo shows.

### The pattern

**A pure module, `firmware/rx/pattern`.** It has two functions:
- `patternStyle(seed)` returns the refresh's style: the cell size, the family and its
  parameters, the shape as up to 25 integer points in the corner's own frame, the grid's
  offset, and the generator's state for the per-cell bits.
- `patternDraw(style, width, height, line)` walks the cells and hands every segment to a
  `line(x0, y0, x1, y1)` callback.

`display.cpp` passes `epaperDrawLine` as the callback. The host tests pass a recorder.

- *Alternative: draw straight into the frame.* Then nothing but the bench could check the
  shape's rules, and those rules are what keep a random shape joining up.

**The cell size is even, 18 to 36 px.** With an even size the half-cell `h` is a whole
pixel, so the midpoint every corner aims at is the same pixel from both sides of an edge.
With an odd size, rounding puts the midpoint at x + 11 for one corner of a 21 px cell and
at x + 10 for the opposite one, so a line jogs by a pixel wherever two such corners meet.

**The shape is computed once per refresh, in float, then rounded.** It lives in the frame
of the top-left corner: from A = (h, 0) to B = (0, h). Each cell mirrors it into its two
corners with integer adds and subtracts.
- *Jagged:* 1 to 3 points at random angles in (0.15, 1.42) rad, sorted, and at random
  radii from 0.35 h to 1.15 h, between A and B.
- *Superellipse:* 24 segments of `|u|^p + |v|^p = h^p`. p is drawn log-uniformly from
  0.6 to 3, so stars (p < 1) come up about a third of the time.
- *Bezier:* 24 segments of the cubic through A, (h, c1·h), (c2·h, h) and B, with c1 and
  c2 from 0.15 to 0.9. It leaves both midpoints at right angles to their edges, so lines
  pass smoothly from cell to cell.
- Every point but A and B is clamped to at most 0.92 h on both axes. That keeps the shape
  inside its quarter and clear of the centre, where the opposite corner's shape could
  otherwise touch it.

The recipe's code is about 10 lines per family. The choice among the families is the
user's, from rendered previews (`_spec/receiver-display.md`, "The Background Pattern").

**The generator is xorshift32, seeded through murmur3's `fmix32`.**
- It gives the same sequence on the host and on the board, so the host tests check
  exactly what the board draws. `rand()` differs between the host's libc and newlib.
- The mixer is needed because xorshift's first outputs from nearby seeds are correlated.
  In the preview, seeds 1 to 8 without it gave cell sizes 36, 35, 34 and so on down to
  29. The host tests use sequential seeds.

**Each refresh's seed comes from the nRF52840's `RNG` peripheral.** `display.cpp` reads
4 bytes from it, with a one-line comment that a later change bringing up the SoftDevice
must switch to `sd_rand_application_vector_get()`.

- *Alternative: hash the tick count.* It is free of hardware, but a schedule that repeats
  after a reboot could draw the same first pattern again. The RNG takes a few lines and
  needs no argument about timing.

**Cost.** The panel holds about 23 × 18 cells, each drawing two shapes of up to 24
segments a few pixels long. That is about 20 000 short Bresenham lines, estimated at a
few milliseconds on the M4F. The drawing happens before `epaperShow()`, inside the gap a
refresh already waits for, so the bus time stays as it is.

### The boxes and the draw order

**`epaper` gains `epaperDrawLine()` and `epaperClearRect()`.** The line is Bresenham
through `drawBlackPixel()`, so it is clipped at the panel's edge. The rectangle whitens
its pixels the same clipped way. Both are driver-level drawing, beside
`epaperFillRect()`.

**`displayShow()` draws in layers:**
1. `epaperClear()`;
2. the pattern;
3. the boxes, each `epaperClearRect()` 4 px past its text;
4. the text.

The inversion in `epaperShow()` then flips all of it together.

**The boxes come from positions `display.cpp` already knows.** No text is measured:
- A reading value's box starts at its field's x plus its leading spaces times
  `DIGITS_WIDTH`. It ends at the end of its unit: `TEMPERATURE_END` for °C, the right
  margin for %.
- The table's box runs from `TABLE_X` to the right margin, and from the header's top to
  the bottom of the last row's cell.
- The counters' box spans their computed x to the right margin.

**The rule goes.** The boxes separate the reading from the table. A rule would need a box
of its own, which would cut a blank band across the pattern and separate nothing more.
`RULE_Y` goes with it.

### Verification

**The change has no bench task** (`.claude/rules/manual-checks-earn-their-place.md`).
- The host tests pin the table's and the counters' strings, and the pattern's rules: the
  shape's contract, its families and sizes, coverage to the edges, and the joins.
- `static_assert`s hold the layout.
- The look was settled from previews rendered with the real fonts and this document's
  arithmetic.

What only the board could show stays unverified:
- the RNG's seeds;
- the drawing time;
- how 1 px lines look on the real panel.

Each of those would show in normal use and is cheap to fix. None decides later work or
hides a serious failure.

## Risks / Trade-offs

- **One space between columns may run values together at their widest**, e.g.
  `7.20 -138 99999999`. → Typical values leave wider gaps, since `-62` sits in a 5-wide
  field. The previews show both typical and wide rows, and the host test pins the widest
  row's string.
- **1 px lines may look faint on the panel.** It has about 120 dpi, and the previews were
  judged on a screen. → It would show the first time anyone looks. The line weight is a
  single place to change in `patternDraw`.
- **No test reaches the `RNG` peripheral.** → If it returned a constant, every refresh
  would show the same pattern. If the wait for a value never ended, the first refresh
  would never come. Either shows at once on the panel.
- **The space under the reading shrinks when the Indoor unit is built.** Between the
  reading's boxes, whose bottom is at y = 75, and the table's box it is 101 px with two
  units built and 79 px with three. → `_spec/receiver-display.md` states the 79 px case
  as the space a later change can count on.
- **A row past its caps can run off the right edge.** → The pixels are clipped at the
  panel's edge. No value the hardware produces gets there in under about 27 years of
  uptime.

## Migration Plan

Reflash the receiver with the `rx` build. There is no state to migrate. To roll back,
revert the change and reflash.
