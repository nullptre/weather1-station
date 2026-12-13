# Proposal

## Why

On the `experiments-rx` panel the temperature and humidity are drawn in 30 px digits, but
their units, `°C` and `%RH`, are 11 px text beside them, so the units read as a footnote. One
line of the panel also goes to the packet in hex, which the serial log already prints in full
for every packet. The request is for units the same size as the digits, with the hex line
gone and the readings bigger, and both values still on one row.

## What Changes

- The hex line (` 01 00 AB 00 …`) is removed from the transmitter section. The radio driver's
  serial line still ends with the whole payload in hex.
- The units are drawn in the same large font as the digits, on the same baseline: `°C` after
  the temperature and `%` after the humidity. `%RH` becomes `%` on the panel, since three
  large cells would not fit beside the humidity.
- The panel shows tenths: `24.8°C  45.1%`. They are rounded from the packet's hundredths, half
  away from zero. The serial log keeps hundredths and `%RH`. A missing value, and every value
  before the first reading, reads `--.-`.
- The large font grows from em 40 to em 50, with digits and units 37 px tall where today's
  digits are 30 px. Its decimal point advances 12 px instead of a full 30 px cell. Both values
  and their units still fit on one row, at their widest `-45.0°C` and `119.0%`.
- The large font becomes the reading font, carrying `-`, `.`, `0`–`9`, `%`, `C` and `°`. The
  font descriptor finds a glyph in a list of the characters the font carries, instead of a
  contiguous range. It can also give a glyph its own advance.
- The reading row gets more clear space above and below. The rule and the receiver's six lines
  stay where they are today.

Out of scope: the production receiver's screen (`firmware/rx`), the packet format, the radio,
and the serial log.

## Capabilities

### New Capabilities

None. `experiments-rx` is a bench experiment, not a capability of the system, so this change
sets `skip_specs: true`.

### Modified Capabilities

None. `radio-packet` still carries hundredths. The rounding to tenths happens only on this
panel.

## Impact

- `firmware/experiments-rx/src/main.cpp`:
  - The scene loses the hex line and gets the new reading row, with tenths formatting.
  - The stored payload bytes (`reading_bytes`) go, because only the hex line read them.
  - The scene's comments change with the layout.
- `firmware/shared/font_digits.cpp` becomes `font_reading.cpp`: DejaVu Sans Mono regenerated
  at em 50, 15 glyphs in a 30 × 38 cell, about 2.3 kB of flash, plus a 15-byte advance table.
- `firmware/shared/font.h`: the descriptor gains the character list and the optional advance
  table and loses `first`/`last`. Its header explains the reading font's size and its narrow
  decimal point.
- `firmware/shared/font.cpp`: the text font gets its character list. Its glyph table does not
  change.
- `firmware/shared/epaper.cpp`, `epaper.h`: `drawChar()` looks a character up in the font's
  list, and `epaperDrawText()` advances by each glyph's own advance.
- Builds:
  - The `experiments-rx` build draws the new scene.
  - The `tx` build compiles all of `firmware/shared/`, fonts and display driver included,
    though it calls neither, so it must keep building.
  - The `native` build compiles none of these files.
- No host tests, since the native environment builds neither the sketch nor the driver
  (`_spec/hardware-architecture.md` §21, "Host Tests Check the Logic, the Bench Checks the
  Hardware"). The rounding's edge cases are checked once on the Mac instead (tasks.md).
