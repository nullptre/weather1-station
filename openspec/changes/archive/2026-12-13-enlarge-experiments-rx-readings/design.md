# Design

## Context

The panel's two fonts share one descriptor in `firmware/shared/font.h`:

- A font carries a contiguous range of characters, from `first` to `last`.
- `drawChar()` in `epaper.cpp` finds a glyph at `c - first`.
- `epaperDrawText()` advances every character by the font's `width`.

The digit font (`font_digits.cpp`) is DejaVu Sans Mono at em 40, `-` through `9` in a
24 × 34 cell. Em 40 was the largest size at which both readings at their widest fit side by
side, with their units in the 9 × 16 text font.

With the units in the large font, the one row is limited by width, not height. It has 378 px
between the 11 px margins. Removing the hex line frees height, which a single row cannot use.
On 2026-12-13 the font recipe was run at every even em from 38 to 56, using Pillow 13.0.0 and
matplotlib's DejaVu Sans Mono 2.35. The same tools regenerate today's `font_digits.cpp` byte
for byte. Each case below is the largest em that leaves at least 10 px between the two
readings at their widest, with the units at the digits' size and a 4 px gap before each unit:

| Values     | Decimal point | Em | Digit height |
|------------|---------------|----|--------------|
| hundredths | full cell     | 40 | 30 px        |
| hundredths | narrow        | 44 | 33 px        |
| tenths     | full cell     | 44 | 33 px        |
| tenths     | narrow        | 50 | 37 px        |

On 2026-12-13 the user decided:

- Both readings stay on one row. Two rows would leave the digits at about 32 px with every
  other line kept.
- `%` replaces `%RH`.
- The panel shows tenths, with a narrow decimal point.

As with the earlier experiments-rx changes, the scene's reasoning lives in the sketch and in
`font.h`, and nothing goes into `_spec/`: no `_spec/` doc describes this experiment's panel.

## Goals / Non-Goals

**Goals:**
- A unit reads as part of its value, at the same height and on the same baseline.
- Every value the SHT45 conversion can produce fits its field. In tenths, the range is
  -45.0 to 130.0 °C and -6.0 to 119.0 %RH (`firmware/tx/convert.h`), five characters at most.

**Non-Goals:**
- No proportional typesetting: only the decimal point gets its own advance.
- No change to the text font's glyphs.
- No clamping of humidity on this panel. The packet carries it unclamped
  (`_spec/hardware-architecture.md` §20), and clamping for display is the production
  receiver's job, after calibrating.
- No change to how a refresh runs, to the radio, or to the serial log.

## Decisions

**The reading font: em 50, 15 glyphs, a 30 × 38 cell.** It replaces the digit font, at the
same recipe, with these differences:

- **The set.** It holds `%`, `-`, `.`, `0`–`9`, `C` and the degree sign, in code order. The
  degree sign is stored for code 0x7F, the same code the text font uses (`FONT_DEGREE_SIGN`),
  so one `°C` string draws in either font. `/` leaves the set: it was there only to keep the
  old range contiguous.
- **The cell.**
  - Width: the advance, 30 px (30.11 at em 50).
  - Height: the ink box over the set, 38 rows with the baseline 37 rows down. `C` and the
    round digits overshoot one row below the baseline.
  - Fit: every glyph's ink lies within x = 1–29 of its cell.
  - Size: rows are 4 bytes, so 152 bytes per glyph and 2280 for the set.
- **Why em 50.**
  - At em 50, `-45.0°C` and `119.0%` together take 362 of the 378 px. That leaves 16 px
    between the end of `°C` and the humidity field.
  - At em 52 that gap drops to 5 px and the two readings run together.
  - Digits and units are 37 px tall.
- **Naming.** It is the reading font (`FONT_READING`, `READING_*` constants, table
  `FONT_DEJAVU_30X38`) in `font_reading.cpp`, because it is no longer only digits.
- *Alternative: units in a second large font at a smaller em.* Not needed: at em 50 the
  units fit at the digits' own size.

**The narrow decimal point.** The `.` ink is 6 px wide at em 50, but a full cell gives it
30 px. The recipe moves its ink to 3 px from the cell's left edge and gives it an advance of
the ink plus 3 px either side, which is 12 px. This advance is the font constant
`READING_POINT_ADVANCE`: the advance table uses it, and so does the sketch's layout.

- The bitmap keeps the full 30 px cell, so every glyph in the table has the same size. The
  columns past the advance are blank. Drawing only ever sets black pixels, so those columns
  never erase the glyph that follows.
- The point still holds still. Every value has exactly one decimal, so in a right-aligned
  field the point is always the second character from the right.
- *Alternative: draw the integer and the fraction separately, overlapping the point's cell.*
  Rejected: the sketch would be doing the font's typesetting. The advance belongs with the
  glyph.
- *Alternative: also narrow the degree sign, which would save another 8 px.* Not needed for
  em 50, and em 52 would not fit even with it.

**The descriptor: a character list and an optional advance table.**

```cpp
struct Font {
    const uint8_t *glyphs;
    const char    *chars;     // the characters carried, in table order
    const uint8_t *advances;  // per glyph, in table order; null: each advances `width`
    uint8_t width;            // cell width, and the advance of a character not carried
    uint8_t height;
    uint8_t row_bytes;
    uint8_t baseline;
};
```

- `drawChar()` finds the character with `strchr(font.chars, c)`. A character that is not
  found draws nothing and advances `width`, as now. `c` is never `'\0'`, because
  `epaperDrawText()` stops there.
- The text font's list is `' '` through `'~'` and then `FONT_DEGREE_SIGN`, written by the
  recipe. Its `advances` is null, and its glyph table does not change.
- `FONT_FIRST` and `FONT_LAST` go. Each table still has a declared size built from its own
  constants. Each character list is checked against its glyph count with a `static_assert`,
  so a list of the wrong length fails to compile.
- The search runs over at most 96 characters, for about 350 characters a scene, once every
  180 s. That cost is nothing next to the refresh.
- *Alternative: keep `first`/`last` for the text font and add a list only for the reading
  font.* Rejected: `drawChar()` would need two lookup paths, one for each font.
- *Alternative: a contiguous range for the reading font.* Rejected: `%` (0x25), `C` (0x43) and
  the degree sign (0x7F) are far apart, so the table would hold dozens of glyphs that are
  never drawn.

**Tenths on the panel, hundredths in the log.** The sketch gains a tenths formatter.
`printReading()` keeps `formatHundredths()`, and the serial log keeps `%RH`.

- **Rounding.** The formatter rounds half away from zero: the magnitude is
  `(|v| + 5) / 10` tenths. A minus sign is printed only when the rounded magnitude is not
  zero, so -0.04 reads `0.0` and -0.05 reads `-0.1`.
- **Missing values.** A packet without both SHT45 bits reads `--.-`, as does every value
  before the first reading. The units stay.
- *Alternative: truncate.* Rejected: 24.89 would read 24.8.

**The layout.** The freed 22 px goes to the reading row and the space around it, so the rule
and the receiver's lines stay where they are today:

```
  y   font
  6   text     TX unit 0    packet 286    reset software
 41   reading     24.8°C        45.1%
 96   text     pack 4044 mV         heard in cycle 411
118   text      14 B    RSSI -48 dBm    LQI 50
143   rule     2 px, x = 11 to 389
154   text     RX EXPERIMENT                cycle 412
              ... the receiver's six lines as today; the last cell ends at y = 280
```

- **The reading row.**
  - Its cell runs from y = 41 to 78, and all of it is ink height.
  - Clear space: 20 px above it, below the heading's ink, and 18 px below it, above the pack
    line's ink. Today these are 13 px and 11 px.
  - Each value is right-aligned in a five-character field. A space is not in the font, so it
    advances 30 px, a digit's width. The field is 4 × 30 + 12 = 132 px.
- **The temperature.** Its field starts at x = 11, and `°C` follows 4 px after the field. At
  its widest it ends at x = 207.
- **The humidity.** It is placed so that the `%` cell ends at the right margin, x = 389, which
  puts its field at x = 223. The sketch derives that position from `EPAPER_WIDTH`,
  `MARGIN_X`, `READING_WIDTH` and `READING_POINT_ADVANCE` instead of writing it down.
- **The packet lines.** The pack line and the RSSI line move to y = 96 and 118, so the RSSI
  line takes the hex line's old place.
- **Before the first reading.** The transmitter section now has two text lines above the rule
  instead of three. A third line at y = 140 would cross the rule at 143. The schedule text
  therefore shrinks to two lines, built from the same constants:
  `listening up to 25 s or until a packet,` (39 characters) and
  `asleep 10 s; heard every 30 s once found` (40 characters, or 41 at a three-digit
  `CYCLE_INTERVAL_S`).
- The mock scene, drawn from `font.cpp`'s table and the em 50 rasterisation, measured all of
  these positions to the pixel, at typical values and at the widest ones.

**The payload bytes leave the sketch's state.** `stats.reading_bytes` and its `memcpy` existed
only for the hex line, so they go. The radio driver's serial line still prints the whole
payload for every packet (`cc1101ReceiveWindow()` in `cc1101.cpp`).

## Risks / Trade-offs

- [The panel and the log disagree in the last digit: the log reads `24.85 C`, the panel
  `24.9°C`] → This is expected rounding. The heading's packet number and "heard in cycle N"
  still tie the two to the same packet.
- [A CRC-valid packet with a value outside the conversion's range, such as -327.68, would
  format to six characters and push the row one cell right] → No transmitter can produce
  one. The codec accepts any int16, and nothing here handles that case.
- [Humidity above 100 shows on the panel, for example `101.3%`] → This is by design: the
  packet carries humidity unclamped (§20), and this experiment shows what was sent.
- [The fonts are regenerated with tools that are not in the repo] → The recipes are in each
  font file's header. The em 40 run reproduced `font_digits.cpp` exactly, so the em 50 run
  differs from it only by the size and the differences above. Pillow goes in a throwaway
  virtual environment under the job's tmp directory, not in the project.

## Migration Plan

`pio run -e experiments-rx` and `pio run -e tx` must build on the Mac, and
`pio test -e native` must still pass. Then the user uploads `experiments-rx` and runs the bench
tasks; only the user uploads to or resets a board. Rollback means reverting the change's
commits. Nothing persists on the device.
