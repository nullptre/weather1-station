# Tasks

The work goes on a branch, `pack-rx-diagnostics-bottom-right`, off `move-to-openspec`. Its
first commit holds these planning artifacts, as the earlier changes' did.

- **Bench tasks.** The user runs them: they upload or reset the board, then paste the serial
  output back or report and photograph what the panel shows. Nothing here uploads to a board
  on its own.
- **`pio`.** It is `~/.platformio/penv/bin/pio`, which is not on the shell's PATH.
- **Commits.** Every task leaves the `rx` build and the native tests passing, so each one
  can be its own commit.

## 1. Reasoning in `_spec/`

- [ ] 1.1 In `_spec/receiver-display.md`, extend "The Diagnostics Table". It says:
  - **Where it sits, by the user's choice of 2026-12-14.** The table and the counters sit
    at the bottom, packed against the right margin, leaving the space under the rule free
    for data a later change adds. That space is the full width and 67 px tall with every
    unit built, or 89 px with two. A later change should plan for the 67 px.
  - **The columns are sized to the values the hardware produces, not to their C types.**
    - The pack voltage stays under about 7.2 V: a 1:2 divider into the SAADC's 3.6 V full
      scale (`transmitter-wiring.md`).
    - The RSSI is −138 to −11 dBm, the CC1101 register's span.
    - The temperature is −45.0 to 130.0 °C, the SHT45 conversion's span.
    - The values that grow with time are capped: packet and uptime at 8 characters,
      `999d 23h` (2.7 years), and the age at `999 d`. Past a cap, only that row shifts.
  - **The counters are unpadded and right-aligned.** A label moves only when a count to
    its right gains a digit, which happens a handful of times in the receiver's life.

  Update the file's opening ("The panel has three parts…") to match. Rewrite the
  sentence about every row fitting the panel's 42 columns, which no longer describes the
  table.

  Verify:
  - `grep -n "The Diagnostics Table" _spec/receiver-display.md` finds the heading the
    spec's `Reasoning:` lines name.
  - `grep -n "42 columns" _spec/receiver-display.md` finds nothing stale.
  - The section reads in its neighbours' length and style.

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

## 3. The panel

- [ ] 3.1 In `firmware/rx/display.cpp`, lay the table and the counters out up from the
  bottom, as design.md's "The layout is computed up from the bottom" says:
  - `COUNTERS_Y` is derived from `EPAPER_HEIGHT`, `MARGIN_X` and `FONT_HEIGHT`.
  - The header's y comes from `text.rows`. `TABLE_Y` goes.
  - The counters' `static_assert` is replaced by one that keeps the header, with every
    unit in `UNITS` built, at least `RULE_Y + 2 + 14`.
  - Rewrite the "top edge of each part" comment, and point it to
    `_spec/receiver-display.md`, "The Diagnostics Table".

  Verify:
  - `pio run -e rx` builds and `pio test -e native` passes.
  - Temporarily appending three unbuilt units to `UNITS` fails the `rx` build on the new
    `static_assert`. Revert afterwards.
- [ ] 3.2 In the same file, place the lines horizontally:
  - `TABLE_X` is derived from `SCENE_TABLE_COLUMNS`. The header and every row start at
    it.
  - The counters start at `EPAPER_WIDTH − MARGIN_X − strlen × FONT_WIDTH`.
  - A `static_assert` checks `TABLE_X ≥ MARGIN_X`.

  Verify: `pio run -e rx` builds and `pio test -e native` passes.

## 4. Bench

- [ ] 4.1 Bench, by the user: upload the `rx` build (`pio run -e rx -t upload`) with unit 0
  transmitting. Photograph the first refresh, about 180 s after boot.

  Verify:
  - The reading and the rule are where they were.
  - Nothing is drawn between the rule and the table's header.
  - The counters are the last line, about as far from the bottom edge as the text is from
    the sides.
  - The table's marked row and the counters line both end at the right margin.
  - Each value is right-aligned under its label, and the columns read apart at today's
    values.

  Record nothing in `_spec/lessons-learned/` unless a result contradicts design.md.

## Workflow follow-up

- Archive the change after the bench check.
- After archive, update `openspec/specs/rx-display/spec.md`'s Purpose so "the diagnostics
  table beneath it" says the table and the counters sit at the bottom.
