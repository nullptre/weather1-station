# Proposal

## Why

On the receiver's panel the large reading is 38 px tall, and the reading with the gap
below it takes about the top 30 % of the panel. The user wants the digits bigger. They also
want the background to alternate white and black from one refresh to the next. The user
chose the reason for the alternation: it tells a fresh screen from a stalled one. The
receiver has no status LED, and its numbers move too slowly to show that a refresh
happened.

## What Changes

- The temperature and humidity stay on one row. That was the user's choice over stacking
  them on two rows, which would have made them larger still. The digits grow to the
  largest size at which `-45.0°C` and `100%` still fit between the margins: about em 67,
  roughly 51 px tall instead of 38.
- The units `°C` and `%` are drawn at about half the digits' size and top-aligned with
  them, so the width they give up goes to the digits. The humidity already shows a whole
  percent with no decimal, so it has no width left to give.
- With the taller row, the rule, the table and the counters move down. The table keeps
  today's line spacing, because everything still fits: with every unit built, the counters
  end at about y = 237 of 300.
- The panel's background alternates. Each refresh the panel takes shows the opposite
  polarity of the one before. A refresh that is declined or fails does not flip it.

Out of scope: the `experiments-rx` scene and its reading font, the table's contents, the
refresh schedule, and the packet.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `rx-display`: two requirements are added. One sets the large reading's layout: one row,
  digits as large as fit, smaller units. The other makes the background alternate on every
  refresh the panel takes.

## Impact

- `firmware/shared/`: two new bitmap fonts in DejaVu Sans Mono, rasterised with the recipe
  in `font_reading.cpp`:
  - a digit font, about em 67, carrying `-`, `.` and `0`–`9`;
  - a unit font at about half that size, carrying `%`, `C` and `°`.
  Together they take about 4 kB of flash. `font.h` declares them. `FONT_READING` stays as
  it is for `experiments-rx`.
- `firmware/rx/display.cpp`: the reading row is laid out from the new fonts, and the
  rule, table and counters positions follow from the row's height. `displayShow()` passes
  an alternating `inverted` to `epaperShow()` and flips it only when the panel took the
  image. `epaperShow(bool inverted)` already exists, so `epaper.cpp` does not change.
- `_spec/receiver-display.md`: gains the reasoning for the reading's size and for the
  alternating background.
- Builds and tests:
  - `rx` and `experiments-rx` must build.
  - `tx` compiles all of `firmware/shared/`, so it must keep building.
  - `native` compiles neither the fonts nor `display.cpp`, so the host tests do not
    change. The new layout and the alternation are checked on the bench
    (`_spec/hardware-architecture.md` §21, "Host Tests Check the Logic, the Bench Checks
    the Hardware").
