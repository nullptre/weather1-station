# Design

## Context

See proposal.md for why. What exists:

- **`firmware/rx/display.cpp`** draws the scene's strings. The reading row is at
  `READING_Y = 20` in `FONT_READING` (em 50, a 30 × 38 cell). The temperature is in a 5-cell
  field and the humidity in a 3-cell field, each right-aligned, with its unit 4 px after it.
  `RULE_Y`, `TABLE_Y` and `COUNTERS_Y` follow from `READING_HEIGHT`, and a `static_assert`
  checks that the counters fit with every unit built. Today the row uses 320 of the 378 px
  between the margins.
- **`FONT_READING`** is shared with `experiments-rx`, which lays out against its 30 px cell.
  Its recipe is in the header of `firmware/shared/font_reading.cpp`.
- **`epaperShow(bool inverted)`** already flips the finished frame before sending it, at no
  extra cost (`epaper.h`). `experiments-rx` alternates it and flips its flag only when the
  call returns true.
- **The tooling.** The recipe needs Pillow and matplotlib's copy of DejaVu Sans Mono. The
  Mac's `python3` has neither, and the repo holds no generator script: the recipe is prose
  in the font files.

The requirements are in `specs/rx-display`. Their reasoning goes into
`_spec/receiver-display.md`, in sections written by task 1. This document covers only how
the change builds them.

## Goals / Non-Goals

**Goals:**
- The digits are the largest the row allows, with the fit checked at compile time, not by
  eye.
- Everything below the reading moves down by exactly the row's extra height, through the
  constants that already derive from it.

**Non-Goals:**
- No change to `FONT_READING`, `FONT_TEXT` or the `experiments-rx` scene.
- No change to the table's line spacing. With every unit built, the counters end at about
  y = 237 of 300, so nothing needs squeezing.
- No host test of the layout or the alternation. The native env links a fake display, and
  neither is logic the receiver's step can get wrong
  (`_spec/hardware-architecture.md` §21).

## Decisions

**Two new fonts: digits at em E, units at em ≈ E/2.** Both are DejaVu Sans Mono, made with
`font_reading.cpp`'s recipe and its narrow decimal point.

- **The digit font** carries `-`, `.` and `0`–`9`, 12 glyphs. Its point advances its ink
  plus 3 px either side, as in the reading font.
- **The unit font** carries `%`, `C` and `°`, 3 glyphs. The `°` is stored for
  `FONT_DEGREE_SIGN`, so one `°C` string draws in it.
- **How E is chosen.** E is the largest em at which this row fits the 378 px between the
  margins, with at least 12 px between the end of `°C` and the humidity field:
  - the temperature field: 4 digit cells and the point's advance;
  - 4 px, then `°C` in two unit cells;
  - the humidity field: 3 digit cells;
  - 4 px, then `%` in one unit cell.
  Scaling the reading font's 30.11 px advance and 38 rows linearly gives about em 67: a
  40 px digit cell about 51 rows tall, a 20 px unit cell about 26 rows tall, and a 16 px
  gap. The recipe's output decides the exact sizes.
- **Why 12 px.** The earlier reading font ran its two readings together at a 5 px gap.
  16 px read clearly. The 12 px floor only applies at `100%`: at two-digit humidities the
  field's blank leading cell adds a whole digit cell to the gap.
- **Naming.** `FONT_DIGITS` in `font_digits.cpp` and `FONT_UNITS` in `font_units.cpp`, with
  `DIGITS_*` and `UNITS_*` constants in `font.h`, alongside `READING_*`.
- *Alternative: units in the existing `FONT_READING`, at today's 30 px cell.* Only one new
  font would be needed, but the units would take 90 px instead of about 60, and the digits
  would stop near em 60, about 46 px.
- *Alternative: units in the text font.* The digits could reach about em 75, but 11 px
  units beside 30 px digits already read as a footnote on `experiments-rx`. That is why
  `FONT_READING` gave its units full height.
- *Alternative: regenerate `FONT_READING` itself.* It would break `experiments-rx`'s
  layout, which is out of scope.

**Units top-aligned by drawing both cells at the same y.** The recipe cuts each cell to the
ink box over its set. In both sets the box's top should be the cap-height overshoot of the
round glyphs, `0` and `C`. If so, drawing the units at `READING_Y` levels their tops with
the digits' tops. The task that generates the fonts checks this in the bitmaps. If a box
top lies elsewhere, the difference becomes a constant in `font.h`, not a guess in
`display.cpp`.

**The fit and the layout as compile-time constants.**
- `HUMIDITY_X` is derived as today: `%` ends at the right margin. The temperature's `°C`
  end is derived from `MARGIN_X`.
- A `static_assert` requires `HUMIDITY_X − (end of °C) ≥ 12`. A font regenerated too
  large therefore fails the build instead of drawing run-together readings.
- `RULE_Y` derives from `DIGITS_HEIGHT` in place of `READING_HEIGHT`. `TABLE_Y`,
  `COUNTERS_Y` and the counters' `static_assert` are unchanged.

**The alternation lives in `displayShow()`.**
- A file-static `inverted` starts false, so the first refresh after boot is black on white.
- `displayShow()` passes it to `epaperShow()` and flips it only when that returns true.
  This is the same rule as in `experiments-rx`, and it is what the spec's "declined or
  fails" clause asks for.
- *Alternative: carry the polarity in `SceneInput`, so the host tests see it.* That would
  add plumbing through `receiver.cpp` and the fake for three lines whose correctness reading
  shows. Rejected.

## Risks / Trade-offs

- **The half-size units may read as a footnote after all.** → Checked on the bench (task
  4). The fix is a larger unit em, paid for in digit size. The compile-time gap check
  keeps the row from overflowing.
- **The widest reading cannot be produced on the bench.** −45.0 °C and 100 % are not
  available. → The `static_assert` checks the fit. A preview rendered from the generated
  bitmaps shows the widest and a typical row at 1:1 before anything is flashed (task 2).
- **A tool version drift.** Pillow or matplotlib newer than the versions in
  `font_reading.cpp` may hint differently. → Pin those versions when generating. The new
  font headers record the versions actually used.

## Migration Plan

Reflash the receiver with the `rx` build. There is no state to migrate. To roll back,
revert the change and reflash.
