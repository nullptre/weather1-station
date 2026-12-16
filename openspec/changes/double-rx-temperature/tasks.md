# Tasks

The work goes on a branch, `double-rx-temperature`, off `move-to-openspec`. Its first
commit holds these planning artifacts, as the earlier changes' did.

- **No bench task.** The tests, the `static_assert`s and the builds verify the change, and
  its look was settled from previews rendered with the real fonts. Nothing here needs the
  user at the board (`.claude/rules/manual-checks-earn-their-place.md`; design.md,
  "Verification").
- **`pio`.** It is `~/.platformio/penv/bin/pio`, which is not on the shell's PATH.
- **Commits.** Every task leaves the `rx` build and the native tests passing, so each one
  can be its own commit. A task that touches `firmware/shared/` also leaves `tx` and
  `experiments-rx` building.

## 1. Reasoning in `_spec/`

- [x] 1.1 In `_spec/receiver-display.md`, rewrite "How Large the Reading Is". It says:
  - **The temperature is twice the humidity's size, by the user's choice of 2026-12-16.**
    That replaces the one row of equal digits chosen on 2026-12-14. The temperature's
    digits are 80 × 102 px, DejaVu Sans Mono at em 134; the humidity's stay 40 × 51 px
    at em 67.
  - **At that size the temperature takes the panel's width.** `-45.0` is 342 of the
    378 px between the margins. The humidity goes under it, at the left margin, and the
    table beside the humidity.
  - **`°C` is a quarter of the digits' height, the user's choice from rendered previews.**
    - At half height, as the humidity's `%` is, `-45.0°C` would need 422 px, and its
      `C` would fall wholly off the panel.
    - The alternatives were `°` alone, inside the margin, and digits at 1.76× (em 118)
      with `°C` at half height.
    - The chosen `°C` is today's unit font. It ends at x = 395, inside the right
      margin's 11 px but on the panel.
  - Keep the reason the humidity's `%` is half the digits' height (on `experiments-rx`,
    11 px units beside 30 px digits read as a footnote). Say that the temperature's
    quarter-height `°C` was chosen over it knowingly.
  - Drop "At least 12 px between the readings", since no two readings share a row any
    more. `font.h` keeps the same lesson for `experiments-rx`'s reading font.

  In "Resolution":
  - Add the sign. **Every temperature carries its sign, by the user's choice of
    2026-12-16:** `+` above zero and `−` below, in the large reading and the table alike.
    - A value that rounds to zero shows `0.0`, with no sign, since it is neither above
      nor below freezing.
    - The table uses the same rule, so the shown unit's column reads exactly as the
      large reading does.
  - Add why the large reading's minus is the minus sign U+2212 rather than the hyphen.
    With every value signed, `+` and `−` take turns in one place. DejaVu's hyphen is half
    the plus's width and sits 5 rows below its bar, so it would look like a different
    weight.
  - The line that whole percent "frees width in the reading row" now says that it keeps
    the humidity narrow, which leaves the table room beside it.

  In "The Large Reading — the Coldest Transmitter", reword each "row" that means the
  reading as "the reading".

  Verify:
  - `grep -n "How Large the Reading Is\|^## Resolution" _spec/receiver-display.md` finds
    the headings the spec's `Reasoning:` lines name.
  - `grep -n "row" _spec/receiver-display.md` finds no stale mention of the reading row.
  - `grep -n "12 px" _spec/receiver-display.md` finds nothing.
- [x] 1.2 In the same file, rewrite "The Diagnostics Table" for the vertical table. It
  says:
  - **The table turns vertical, by the user's choice of 2026-12-16:** a column per unit,
    and rows labelled `V`, `dBm`, `pkt`, `age` and `°C`. A row per unit was 36 columns,
    324 px. Beside the humidity's 144 px there are 216 px, 24 columns, which a column per
    unit fills at 6 characters each.
  - **It holds the units built today.**
    - A column for the Indoor unit would make the table 31 columns, 279 px, and run it
      into the humidity.
    - The user chose that a third built transmitter fails the receiver's build, so the
      change that builds Indoor re-plans the layout knowing what it needs.
  - **The caps.**
    - The packet number holds 6 digits. The transmitter counts from 0 at every boot, so
      that is 347 days at the bench's 30 s and 9.5 years at 300 s.
    - The uptime reads `5h07m`, then `12d05h`, then whole days.
    - The age holds up to `999 d`, and the temperature up to `+130.0`.
  - **The marker is a `<` before the shown unit's ID.**
  - Turn "A transmitter's row" and "The receiver's row" into columns. Keep their reasons.
  - The paragraph on where the table sits keeps the bottom and the right margin. It
    replaces the 101 px / 79 px under the reading with the space now left for later
    data: under the humidity, about 150 × 60 px with 10 px clear of every box. Compute
    the figure from `display.cpp`'s constants.

  Verify:
  - `grep -n "The Diagnostics Table" _spec/receiver-display.md` finds the heading.
  - `grep -n "999d 23h\|8 characters\|101 px\|79 px" _spec/receiver-display.md` finds
    nothing stale.
  - Both sections read in their neighbours' length and style.

## 2. The large font

- [x] 2.1 Generate `firmware/shared/font_large.cpp` as design.md's "The fonts" says:
  - First check the recipe. Regenerate `font_digits.cpp`'s table with the same script and
    confirm that it matches byte for byte.
  - Then generate `FONT_DEJAVU_80X102` at em 134. Its set is `+`, `-` and `.`, then `0`
    to `9`, with the `-` taken from U+2212. Use an 80 × 102 cell with the baseline 100
    rows down, and move the point to start 3 px in, advancing 22 px.
  - Give each row its glyph comment. Copy the provenance, the licence and the recipe's
    differences from `font_digits.cpp`'s header.
  - In `font.h`:
    - add the `LARGE_*` constants and the `extern`s;
    - rewrite the paragraph on the receiver's fonts. The temperature's digits are at em
      134, the humidity's at em 67, and the units at em 34: half the humidity's digits,
      a quarter of the temperature's. Point to `_spec/receiver-display.md`, "How Large
      the Reading Is".
    - Extend the storage paragraph: 1020 bytes per glyph and 13 260 for the large
      font.

  Verify:
  - `grep -c "// @" firmware/shared/font_large.cpp` counts 13 glyphs.
  - `pio run -e rx`, `-e tx` and `-e experiments-rx` build.

## 3. The scene

- [x] 3.1 In `firmware/shared/units.h`, make `UNITS` `static constexpr`, and add
  `UNITS_BUILT`: a `constexpr` count of the built units, written as one recursive return
  expression. Give it a one-line comment that the receiver's layout is checked against it.

  Verify: `pio run -e rx`, `-e tx` and `-e experiments-rx` build, and
  `pio test -e native` passes.
- [x] 3.2 In `firmware/rx/scene.cpp`, make `sceneTenths()` sign every value that does not
  round to zero, as design.md's "The scene" says, and update its comment in `scene.h`.

  In `test/test_scene/test_scene.cpp`:
  - The rounding test reads `+24.9`, `-0.1`, `0.0` from both −0.04 and 0.04, `+0.1`
    from 0.05, `-12.3` and `-45.0`.
  - Every pinned string with a positive temperature gains its `+`.
  - A new test asserts that the large reading and the shown unit's table temperature are
    the same string.

  Until 4.1 the reading row draws the `+` as a blank cell, since `FONT_DIGITS` has no
  `+`.

  Verify: `pio test -e native` passes and `pio run -e rx` builds.
- [x] 3.3 Turn the table vertical, as design.md's "The scene" says.
  - In `scene.h`:
    - add `SCENE_LABEL_COLUMNS` 3, `SCENE_UNIT_COLUMNS` 7 and `SCENE_TABLE_LINES` 6;
    - derive `SCENE_TABLE_COLUMNS` from `UNITS_BUILT`;
    - replace `header`, `rows` and `row[]` with `table[SCENE_TABLE_LINES][…]`.
  - In `scene.cpp`:
    - compose the six lines with `*` widths from those constants, marking the shown
      unit as `<TX<n>`;
    - give the receiver's column no `°C`;
    - make `sceneUptime()` write `5h07m`, `12d05h`, then whole days;
    - point the format's comment to `_spec/receiver-display.md`, "The Diagnostics
      Table".
  - In `display.cpp`, draw `text.table` at `TABLE_X` and at
    `TABLE_Y = COUNTERS_Y − LEADING − SCENE_TABLE_LINES × PITCH`, which is where the
    table ends up. `tableY()` goes. The table's box covers six lines, and the reading row
    stays as it is until 4.1.

  In the tests, rewrite the table's tests as columns:
  - the marked header;
  - a column never heard;
  - the pack voltage left out;
  - a packet without the SHT45 values;
  - only the shown column marked;
  - a column per built transmitter, then `RX`, with the header exactly
    `SCENE_TABLE_COLUMNS` long;
  - the receiver on USB, on its battery, and before any noise floor.

  Then:
  - The uptime's three forms: 0 → `0h00m`, 23:59:59 → `23h59m`, one day → `1d00h`, 99
    days 23 h → `99d23h`, 100 days → `100d`.
  - Fifty days up reads `50d07h`.
  - The widest-values test asserts the spec's "The widest rows" lines exactly, the
    header at `SCENE_TABLE_COLUMNS`, and every line at most `SCENE_COLUMNS`. The
    counters stay at their caps.
  - An 8-digit packet number takes the space before it and shifts only its own line.

  Verify: `pio test -e native` passes and `pio run -e rx` builds.

## 4. The panel

- [x] 4.1 In `firmware/rx/display.cpp`, lay out the reading as design.md's "The layout"
  says:
  - Draw the temperature in `FONT_LARGE` at `TEMPERATURE_Y = MARGIN_X`, its field at
    `MARGIN_X` and its `°C` in `FONT_UNITS`.
  - Draw the humidity in `FONT_DIGITS` at `MARGIN_X` and `TABLE_Y`.
  - Derive `TEMPERATURE_END` and `HUMIDITY_END`, and give `readingX()` the cell width as
    a parameter.
  - Add the three `static_assert`s with `BOX_MIN_GAP` 10. The table-versus-humidity
    assert's message names a third built transmitter.
  - Take the boxes from the same positions.
  - Remove `READING_Y`, `HUMIDITY_X`, `READING_MIN_GAP`, `TABLE_MIN_GAP` and their
    asserts.
  - Point the reading's comment to `_spec/receiver-display.md`, "How Large the Reading
    Is".

  Verify:
  - `pio run -e rx` builds and `pio test -e native` passes.
  - Temporarily marking `UNITS[2]` built fails the `rx` build on the table-versus-humidity
    assert. Revert afterwards.
- [ ] 4.2 Remove the point from `FONT_DIGITS`, which nothing draws any more:
  - In `font_digits.cpp`, remove the point's glyph and the advances table. `DIGITS_CHARS`
    becomes `-0123456789`, and the recipe comment names the new set.
  - In `font.h`, `DIGITS_GLYPHS` becomes 11 and `DIGITS_POINT_ADVANCE` goes. Fix the
    comments that mention it.

  Verify:
  - `grep -rn "DIGITS_POINT_ADVANCE" firmware` finds nothing.
  - `pio run -e rx`, `-e tx` and `-e experiments-rx` build, and `pio test -e native`
    passes.

## Workflow follow-up

- Archive the change once every task is done. Report it as verified by tests and builds,
  not as seen working on the panel.
- After archive, update `openspec/specs/rx-display/spec.md`'s Purpose. It should say that
  the temperature is drawn above the humidity at twice its size, that every temperature
  is signed, and that the table is a column per unit beside the humidity.
