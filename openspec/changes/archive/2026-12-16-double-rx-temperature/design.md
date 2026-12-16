# Design

## Context

See proposal.md for why. What exists:

- **`firmware/rx/scene.cpp`** composes every string the panel shows.
  - `sceneTenths()` formats every temperature, in the large reading and in the table. It
    drops the minus on a value that rounds to zero.
  - The table is a row per unit: `COLUMNS_FORMAT` `"%-3s%5s%5s%9s%6s"`, then `"%6s"`
    for a transmitter's °C and a trailing `" <"` for the marker. `SceneText` holds
    `header`, `rows` and `row[UNIT_COUNT + 1]`.
  - `sceneUptime()` writes `12d 03h`, 7 characters.
  - `scene.h` restates a marked row's width as `SCENE_TABLE_COLUMNS = 36`, and a host
    test checks it against the strings.
- **`test/test_scene/test_scene.cpp`** pins every table string and the uptime's, and
  checks the widest values at the 8-character caps.
- **`firmware/rx/display.cpp`** draws the reading row at `READING_Y = 20`.
  - Both values are in `FONT_DIGITS`, 40 × 51 at em 67, with their units in
    `FONT_UNITS`, 20 × 25 at em 34.
  - The table's y comes from `text.rows` through `tableY()`, and `TABLE_X` from
    `SCENE_TABLE_COLUMNS`.
  - A `static_assert` keeps the table's box `TABLE_MIN_GAP`, 14 px, below the reading's
    with every unit in `UNITS` built. Another keeps `-45.0°C` and `100%` apart on one
    row.
  - The boxes come from positions the file already knows, with no text measured.
- **`firmware/shared/units.h`** declares `UNITS` as `static const`. Every initialiser is
  a constant, including `CC1101_PATABLE_0DBM`, and every use only reads it. Units 0 and 1
  are built; Indoor is not.
- **The fonts.**
  - `font_digits.cpp` holds 12 glyphs, `-`, `.` and `0`–`9`, with a narrow point and an
    advances table. Its comments give the recipe.
  - `FONT_DIGITS` and `FONT_UNITS` are drawn only by `display.cpp`.
  - `Font`'s sizes are `uint8_t`, which holds an 80 × 102 cell. `drawChar()` indexes the
    glyph table in `size_t` and drops any pixel off the panel.
- **The recipe was re-run during exploration** with DejaVu Sans Mono 2.35 (matplotlib
  3.11.2's copy) and Pillow 13.0.0. It reproduced every glyph of `font_digits.cpp`, the
  moved point included, and every glyph of `font.cpp`.
- **Builds.** `native` compiles `scene.cpp` but neither `display.cpp` nor the fonts.
  Every board env compiles `firmware/shared/`. `display.cpp`'s one `constexpr` function,
  `tableY()`, is a single return expression, which compiles under C++11 as well as later
  standards.

The requirements are in `specs/rx-display`. Their reasoning goes into
`_spec/receiver-display.md`, in "How Large the Reading Is", "Resolution" and "The
Diagnostics Table", which task 1 writes. This document covers only how the change builds
them.

## Goals / Non-Goals

**Goals:**
- Every position and width derives from the fonts' constants and the scene's column
  constants. The layout's limits are `static_assert`s, so a wrong constant or a third
  built transmitter fails the build instead of drawing overlapping boxes.
- The host tests keep pinning every string the table shows.

**Non-Goals:**
- No host test of pixel positions. The `native` env compiles neither `display.cpp` nor
  `epaper.cpp`, as before.
- No change to the pattern, the boxes' 4 px, the alternating background, the counters
  line or the refresh schedule.
- No layout for a third transmitter.

## Decisions

### The fonts

**A new font, `FONT_LARGE`, 80 × 102 px, in `font_large.cpp`.** It is `font_digits.cpp`'s
recipe at em 134, with these differences:
- The set is `+`, `-`, `.` and `0`–`9`, 13 glyphs in code order.
- The `-` is rasterised from U+2212 MINUS SIGN. At em 134 the hyphen's ink is 34 px wide
  on rows −42..−32. The plus's bar and U+2212 are both 69 px wide on rows −47..−37.
  Why the large reading needs the minus sign: `_spec/receiver-display.md`, "Resolution".
- The cell is the advance, 80 px (80.67), and the ink box over the set, 102 rows with the
  baseline 100 rows down. The round digits start on the cell's top row, so `FONT_UNITS`
  drawn at the same y has its top level with them, as it is with `FONT_DIGITS` today.
- The point's ink, 16 px, moves to start 3 px from the cell's left edge, and the point
  advances `LARGE_POINT_ADVANCE`, 22 px.
- `font.h` gains `LARGE_WIDTH` 80, `LARGE_HEIGHT` 102, `LARGE_ROW_BYTES` 10,
  `LARGE_BASELINE` 100, `LARGE_GLYPHS` 13 and `LARGE_POINT_ADVANCE` 22. The table is
  13 × 10 × 102 = 13 260 bytes.

- *Alternative: draw `FONT_DIGITS` in 2 × 2 blocks.* `font.h` says why a magnified glyph
  looks worse: it keeps the small glyph's pixels as 2 px stairs. Rasterising at em 134
  costs 13 KB of the nRF52840's 1 MB of flash.

**`FONT_DIGITS` loses its point.** After the change it draws only the humidity, which has
no point: `-` for the `--` placeholder, and `0`–`9`. The point's glyph,
`DIGITS_POINT_ADVANCE` and the advances table go, and every glyph advances its cell. Its
`-` stays the hyphen: the humidity is never signed, and `--` keeps its look.

- *Alternative: keep it.* That would leave 255 bytes of glyph that nothing draws and a
  constant that nothing reads.

**The temperature's `°C` is `FONT_UNITS`, unchanged:** em 34, half the humidity's digits
and a quarter of the temperature's. No new unit font is needed.

### The scene

**`sceneTenths()` signs every value that does not round to zero:** `+` when the rounded
tenths are above zero, `-` below, nothing at zero.
- The large reading and the table share it, so they agree by construction.
- The strings keep the ASCII `-`. `FONT_LARGE`'s `-` glyph is the minus sign, and the
  text font's is its hyphen.
- `SceneText::temperature[8]` already holds `+130.0`.

**The table becomes the lines of a vertical table.** `SceneText` replaces `header`,
`rows` and `row[]` with `table[SCENE_TABLE_LINES][SCENE_COLUMNS + 1]`.
- `SCENE_TABLE_LINES` is 6: the header, then `V`, `dBm`, `pkt`, `age` and `°C`.
- Each line is a label in `SCENE_LABEL_COLUMNS`, 3, then a field of `SCENE_UNIT_COLUMNS`,
  7, per built transmitter, then one for the receiver. A field is one space and 6
  characters, right-aligned.
- The `°C` line has no receiver field, so it ends after the last transmitter.
- The formats take their widths from those constants through `snprintf`'s `*` width
  (`"%-*s"`, `"%*s"`). The constants are then the single source of the column widths.
  `SCENE_TABLE_COLUMNS = SCENE_LABEL_COLUMNS + SCENE_UNIT_COLUMNS × (UNITS_BUILT + 1)` is
  derived rather than restated, and the host test still asserts the header's length
  against it.
- The marker is a `<` before the shown unit's ID. `<TX0` fits its field, so a marked table
  is as wide as an unmarked one, unlike today's trailing ` <`.
- A value past 6 characters takes its field's space, and anything wider shifts the rest of
  its line, as `snprintf` does today.

- *Alternative: compose each unit's column as a block and let `display.cpp` place the
  columns.* That would move the alignment into `display.cpp`, which the native tests do
  not compile. Lines keep every string testable.

**`units.h` counts the built units at compile time.** `UNITS` becomes `static constexpr`,
and `UNITS_BUILT` is a `constexpr` count over it. The count is written as one recursive
return expression, like `tableY()`, so it compiles under C++11. Every reader of `UNITS`
stays as it is. The earlier change avoided this because `UNITS` was `static const`, and
the one-word change makes it possible.

**The uptime fits 6 characters.** `sceneUptime()` writes `5h07m` below a day, `12d05h`
below 100 days, and whole days such as `150d` after that.

- *Alternative: keep days and hours past 100 days.* `100d00h` is 7 characters, so it would
  take its field's space and touch TX1's packet number in the same line. A receiver on
  USB reaches 100 days easily. Past that, the hours tell nobody anything.

**Packet numbers cap at 6 digits.** The transmitter counts from 0 at every boot
(`firmware/tx/cycle.cpp`). 999 999 lasts 347 days at the bench's 30 s interval and 9.5
years at 300 s. Past that, the number follows the overflow rule above.

### The layout

The constants live in `display.cpp`. The figures are for today's two built units:

| Part | x | y |
|---|---|---|
| temperature, `FONT_LARGE` | its field starts at `MARGIN_X`, 11; `°C` ends at `TEMPERATURE_END`, 397 (ink to 395) | `TEMPERATURE_Y = MARGIN_X`, 11 |
| humidity, `FONT_DIGITS` | its field starts at `MARGIN_X`; `%` ends at `HUMIDITY_END`, 155 | `TABLE_Y` |
| table, `FONT_TEXT` | `TABLE_X = EPAPER_WIDTH − MARGIN_X − SCENE_TABLE_COLUMNS × FONT_WIDTH`, 173 | `TABLE_Y = COUNTERS_Y − LEADING − SCENE_TABLE_LINES × PITCH`, 136 |
| counters, `FONT_TEXT` | right-aligned, as today | `COUNTERS_Y`, 274, as today |

- `TEMPERATURE_END = MARGIN_X + 4 × LARGE_WIDTH + LARGE_POINT_ADVANCE + UNIT_GAP +
  2 × UNITS_WIDTH`. The field holds a sign, two digits, the point and a digit, so `°C`
  ends there for every temperature.
- `HUMIDITY_END = MARGIN_X + 3 × DIGITS_WIDTH + UNIT_GAP + UNITS_WIDTH`. The field is
  three digit cells at the left margin, so `100` starts at the margin and `57` one cell
  in.
- `TABLE_Y` no longer depends on the units, because the table always has six lines.
  `tableY()` goes.
- With `TEMPERATURE_Y = MARGIN_X`, the round digits start as far below the top edge as the
  counters' ink ends above the bottom. Today's 20 would leave only 6 px between the
  temperature's box and the table's.
- `readingX()` gains the cell width as a parameter, since the two values now use
  different fonts.
- `READING_Y`, `HUMIDITY_X`, `READING_MIN_GAP`, `TABLE_MIN_GAP` and their asserts go with
  the row.

**`static_assert`s hold the layout:**
- `TEMPERATURE_END ≤ EPAPER_WIDTH`: `°C` stays on the panel. Its box runs to the panel's
  edge, where `epaperClearRect()` clips it.
- `TABLE_X − BOX_MARGIN ≥ HUMIDITY_END + BOX_MARGIN + BOX_MIN_GAP`: the table's box stays
  clear of the humidity's. With the Indoor unit built, `SCENE_TABLE_COLUMNS` becomes 31
  and `TABLE_X` 110, so this assert fails, as the spec's "Another unit is built" requires.
  Its message names that case.
- `TABLE_Y − BOX_MARGIN ≥ TEMPERATURE_Y + LARGE_HEIGHT + BOX_MARGIN + BOX_MIN_GAP`: the
  table's and the humidity's boxes stay clear below the temperature's.
- `BOX_MIN_GAP`, 10, replaces `TABLE_MIN_GAP`, 14. The approved previews leave 10 px
  between the humidity's box and the table's, and 15 px below the temperature's box. One
  floor serves both.

- *Alternative: `static_assert(UNITS_BUILT <= 2)`.* That states the limit but not its
  reason. The geometric assert fails for the actual reason, and it moves with the widths
  if they change.

**The boxes come from the same positions:**
- the temperature's, from its value's first character to `TEMPERATURE_END`,
  `LARGE_HEIGHT` tall;
- the humidity's, from its value's first character to `HUMIDITY_END`, `DIGITS_HEIGHT`
  tall;
- the table's, from `TABLE_X` to the right margin, over six lines;
- the counters', as today.

### Verification

**The change has no bench task** (`.claude/rules/manual-checks-earn-their-place.md`).
- The host tests pin the signs, the table's lines at typical and at widest values, the
  overflow of an 8-digit packet number, the uptime's three forms and the marker.
- `static_assert`s hold the geometry and the limit of two transmitters. Task 4 checks
  that the limit fires by marking Indoor built for one build.
- The font recipe is checked first by regenerating `font_digits.cpp`'s table byte for
  byte, then the new table is generated with the same script. Its row comments show each
  glyph.
- The look was settled from previews rendered with the real fonts and this arithmetic. The
  user chose this one on 2026-12-16.

Only the panel could show how 102 px digits look at its 120 dpi. A misjudged look would
show at the first glance and would be fixed in a follow-up change.

## Risks / Trade-offs

- **`°C` at a quarter of the digits' height may read as a footnote.**
  `_spec/receiver-display.md` records that 11 px units beside 30 px digits did on
  `experiments-rx`. → The user chose it from the preview. Moving to half height or to `°`
  alone would be one font and one constant.
- **The humidity's box and the table's box are 10 px apart, less than the 14 px the table
  kept below the reading before.** → The previews showed that it reads, and
  `BOX_MIN_GAP` is one constant.
- **The Indoor unit cannot be marked built without a layout change.** → This is the
  user's choice, and the build failure says so.
- **An 8-digit packet number runs into the `pkt` label.** → That takes 999 999 packets
  without a transmitter reboot: 347 days at the bench interval.
- **13 KB more flash.** → That is about 1.3 % of the nRF52840's 1 MB, and the `rx` build's
  size report shows it.

## Migration Plan

Reflash the receiver with the `rx` build. There is no state to migrate. To roll back,
revert the change and reflash.
