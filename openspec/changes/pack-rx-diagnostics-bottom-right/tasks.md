# Tasks

The work goes on a branch, `pack-rx-diagnostics-bottom-right`, off `move-to-openspec`. Its
first commit holds these planning artifacts, as the earlier changes' did.

- **Bench tasks.** The user runs them: they upload or reset the board, then paste the serial
  output back or report and photograph what the panel shows. Nothing here uploads to a board
  on its own.
- **`pio`.** It is `~/.platformio/penv/bin/pio`, which is not on the shell's PATH.
- **Commits.** Every task leaves the `rx` build and the native tests passing, so each one
  can be its own commit. A task that touches `firmware/shared/` also leaves `tx` and
  `experiments-rx` building.

## 1. Reasoning in `_spec/`

- [ ] 1.1 In `_spec/receiver-display.md`, extend "The Diagnostics Table". It says:
  - **Where it sits, by the user's choice of 2026-12-14.** The table and the counters sit
    at the bottom, packed against the right margin. The space under the reading is left
    for data a later change adds, in a box of its own. That space is 79 px tall with
    every unit built and 101 px with two, and a later change should plan for the 79 px.
  - **The columns are sized to the values the hardware produces, not to their C types.**
    - The pack voltage stays under about 7.2 V: a 1:2 divider into the SAADC's 3.6 V full
      scale (`transmitter-wiring.md`).
    - The RSSI is −138 to −11 dBm, the CC1101 register's span.
    - The temperature is −45.0 to 130.0 °C, the SHT45 conversion's span.
    - The values that grow with time are capped: packet and uptime at 8 characters,
      `999d 23h` (2.7 years), and the age at `999 d`. Past a cap, only that row shifts.
  - **The counters are unpadded and right-aligned.** A label moves only when a count to
    its right gains a digit, which happens a handful of times in the receiver's life.

  Rewrite the sentence about every row fitting the panel's 42 columns, which no longer
  describes the table.

  Verify:
  - `grep -n "The Diagnostics Table" _spec/receiver-display.md` finds the heading the
    spec's `Reasoning:` lines name.
  - `grep -n "42 columns" _spec/receiver-display.md` finds nothing stale.
- [ ] 1.2 In the same file, add a section "The Background Pattern" after "The Background
  Alternates". It says:
  - **Why, the user's of 2026-12-14.** A pattern drawn fresh at every refresh makes each
    refresh look unique. That adds to what the alternating background already shows: a
    stalled screen stands out from across the room.
  - **Why any random shape joins up.** A Truchet cell joins its edge midpoints in two
    pairs, each around one corner. Any shape that starts and ends at those two midpoints
    and stays inside that corner's quarter meets its neighbours' lines at the same pixels.
    The cell size is even so that the midpoint is a whole pixel.
  - **One shape per refresh, chosen by the user from rendered previews over a mix within
    one refresh.** The texture stays consistent across the panel, and the variety moves
    to the next refresh. The three families are jagged, superellipse and Bezier. A rippled
    arc was dropped: at these cell sizes its 3 px ripple turned into stairs.
  - **Text sits on blank boxes, 4 px past it, without frames.** The user preferred these
    to framed boxes. A reading's box starts at its first character, so its field's blank
    cells show the pattern. The boxes separate the reading from the table, so the rule
    went.

  Update the file's opening ("The panel has three parts…") to name the background and
  drop the rule.

  Verify:
  - `grep -n "The Background Pattern" _spec/receiver-display.md` finds the heading the
    spec names.
  - `grep -n "rule" _spec/receiver-display.md` finds no stale mention of the panel's rule.
  - Both sections read in their neighbours' length and style.

## 2. The scene

- [ ] 2.1 In `firmware/rx/scene.cpp`:
  - Narrow `COLUMNS_FORMAT` to `"%-3s%5s%5s%9s%6s"` and `ROW_FORMAT`'s °C field to
    `"%6s"`, as design.md's table gives them.
  - Rewrite the comment above them, which names the C types' widest values. Name the
    caps instead and point to `_spec/receiver-display.md`, "The Diagnostics Table".
  - In `scene.h`, add `SCENE_TABLE_COLUMNS = 36` beside `SCENE_COLUMNS`, with a one-line
    comment that a marked row at the caps is exactly that wide.

  In `test/test_scene/test_scene.cpp`:
  - Update the pinned header, transmitter and receiver strings.
  - Replace the widest-values test's types'-limits inputs with design.md's caps. Assert
    the strings, a marked row of exactly `SCENE_TABLE_COLUMNS`, and every line at most
    `SCENE_COLUMNS`.
  - Add a test for the spec's "A value wider than its column": a ten-digit sequence
    takes the space before it and shifts the values after it by one character, and the
    other rows stay as they were.

  Verify: `pio test -e native` passes and `pio run -e rx` builds.
- [ ] 2.2 In `firmware/rx/scene.cpp`, change the counters to `"heard %lu  missed %lu  CRC
  bad %lu"`. Rewrite their comment, which explains the padding, to say the line is
  right-aligned and fills `SCENE_COLUMNS` at 7, 5 and 5 digits.

  In the tests:
  - Update the counters strings, e.g. `heard 2880  missed 3  CRC bad 0`.
  - In the widest-values test, use 9999999, 99999 and 99999, and assert a line of
    exactly `SCENE_COLUMNS`.

  Verify: `pio test -e native` passes and `pio run -e rx` builds.

## 3. The pattern

- [ ] 3.1 Write `firmware/rx/pattern.h` and `pattern.cpp` as design.md's "The pattern"
  says:
  - `fmix32` and xorshift32.
  - `patternStyle(seed)`: an even cell size from 18 to 36, a family with equal odds and
    its parameters, the shape as integer points from A to B clamped to 0.92 h, and the
    grid's offset.
  - `patternDraw(style, width, height, line)`: per cell, one random bit chooses the
    corners, and the shape is mirrored into each.
  - The header comment points to `_spec/receiver-display.md`, "The Background Pattern".

  Add `+<rx/pattern.cpp>` to the `native` env's `build_src_filter` in `platformio.ini`.

  In a new `test/test_pattern/test_pattern.cpp`, over 10 000 sequential seeds:
  - Every shape starts at (h, 0), ends at (0, h), and keeps every other point within
    0..0.92 h on both axes.
  - Every cell size is even and from 18 to 36. All three families occur, each between
    25 % and 42 % of the seeds.
  - The same seed gives the same segments, recorded through the callback, and seeds 1
    and 2 give different ones.
  - The segments `patternDraw` hands over at 400 × 300 reach all four edges of the
    panel.

  Verify: `pio test -e native` passes and `pio run -e rx` builds.

## 4. The panel

- [ ] 4.1 In `firmware/shared/epaper.h` and `epaper.cpp`, add `epaperDrawLine(x0, y0, x1,
  y1)` and `epaperClearRect(x, y, w, h)`, as design.md's "The boxes and the draw order"
  says, each with a one-line comment in the header beside `epaperFillRect()`.

  Verify: `pio run -e rx`, `-e tx` and `-e experiments-rx` build.
- [ ] 4.2 In `firmware/rx/display.cpp`, lay the table and the counters out up from the
  bottom, as design.md's "The layout is computed up from the bottom" says:
  - `COUNTERS_Y` is derived from `EPAPER_HEIGHT`, `MARGIN_X` and `FONT_HEIGHT`.
  - The header's y comes from `text.rows`. `TABLE_Y`, `RULE_Y` and the rule's
    `epaperFillRect()` go.
  - The counters' `static_assert` is replaced by one that keeps the table's box, with
    every unit in `UNITS` built, at least 14 px below the reading's boxes.
  - Rewrite the "top edge of each part" comment, and point it to
    `_spec/receiver-display.md`, "The Diagnostics Table".

  Verify:
  - `pio run -e rx` builds and `pio test -e native` passes.
  - Temporarily appending four unbuilt units to `UNITS` fails the `rx` build on the new
    `static_assert`. Revert afterwards.
- [ ] 4.3 In the same file, place the lines horizontally:
  - `TABLE_X` is derived from `SCENE_TABLE_COLUMNS`. The header and every row start at
    it.
  - The counters start at `EPAPER_WIDTH − MARGIN_X − strlen × FONT_WIDTH`.
  - A `static_assert` checks `TABLE_X ≥ MARGIN_X`.

  Verify: `pio run -e rx` builds and `pio test -e native` passes.
- [ ] 4.4 In the same file, draw the background and the boxes:
  - Read a 4-byte seed from the `RNG` peripheral each refresh. Add the one-line comment
    about the SoftDevice from design.md.
  - Draw in design.md's order: clear, pattern through `epaperDrawLine`, the four boxes
    4 px past their text through `epaperClearRect`, then the text.
  - The boxes come from the positions design.md lists, with no text measured.
  - Point the drawing's comment to `_spec/receiver-display.md`, "The Background Pattern".

  Verify: `pio run -e rx` builds and `pio test -e native` passes.

## 5. Bench

- [ ] 5.1 Bench, by the user: upload the `rx` build (`pio run -e rx -t upload`) with unit 0
  transmitting. Photograph the first three refreshes, about 180 s apart, and paste the
  serial log.

  Verify:
  - Each refresh shows a different pattern over the whole panel, edge to edge, and the
    second is inverted with its pattern.
  - The lines join across cell edges without gaps or jogs.
  - No pattern pixel shows inside a box, and the text reads as clearly as before. Judge
    whether 1 px lines are too faint.
  - The reading is where it was, the rule is gone, and the table's marked row and the
    counters end at the right margin, with the counters as the last line.
  - Each refresh logs about the 1867 ms of
    `_spec/lessons-learned/rx-firmware-1214-bench.md`.

  Record nothing in `_spec/lessons-learned/` unless a result contradicts design.md.

## Workflow follow-up

- Archive the change after the bench check.
- After archive, update `openspec/specs/rx-display/spec.md`'s Purpose. It should name the
  background pattern and the boxes, and say that the table and the counters sit at the
  bottom.
