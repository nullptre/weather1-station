# Design

## Context

The display driver (`firmware/shared/epaper.cpp`) owns a 400 × 300 one-bit framebuffer. Its
only drawing is a fixed text grid: up to 13 lines of 42 characters in the 9 × 16 font, with
11 px side margins, a 22 px line pitch and a 2 px rule under line 0. `epaperShowLines()` and
`epaperShowBlank()` both call the private `refresh()`. It runs the 180 s guard, clears the
frame, draws the lines and flips the frame if inversion was asked for. It then writes both
RAM planes, updates, sleeps the panel and parks it. Nothing in the driver can draw a second
font, or put a rule anywhere but under the first line. The only caller is
`firmware/experiments-rx/src/main.cpp`; `firmware/rx` has no source yet.

The 9 × 16 font (`firmware/shared/font.cpp`) is DejaVu Sans Mono, rasterised by a recipe
written into that file's header. On 2026-12-13 the recipe, run with Pillow 13.0.0 and the
DejaVu Sans Mono that matplotlib 3.11.2 ships, regenerated all 3040 bytes of the table
exactly. That copy of the font is version 2.35, where `font.cpp` names 2.37; at em 15 the
output is the same either way. `font.h` already argues against magnifying a small font
(`font.h`, first paragraph; `drawChar()` in `epaper.cpp`).

Why the four scenes exist, and why the text scenes alternate between white and black, is
written in the sketch's header comment and above `updateDisplay()`. Nothing in `_spec/`
describes this experiment's scene. As with the previous experiments-rx change, the scene's
why stays in the sketch, and nothing goes into `_spec/`.

## Goals / Non-Goals

**Goals:**
- The temperature and humidity are the first thing read on the panel, from across the
  bench.
- Every line in the transmitter section describes the same packet, and every line below the
  rule describes the receiver.

**Non-Goals:**
- No general graphics layer: text in a font, filled rectangles, and nothing else.
- No change to how a refresh is run: the command sequence, the 180 s guard, the sleep, the
  parking and the timeouts all stay as they are.
- No change to the serial log or the radio cycle.

## Decisions

**The sketch draws the scene and the driver shows it.** `epaper.h` replaces
`epaperShowLines()` and `epaperShowBlank()` with:

```cpp
void     epaperClear();                                  // start a scene: all white
uint16_t epaperDrawText(uint16_t x, uint16_t y,          // top-left of the first cell;
                        const char *text, const Font &font);  // returns x after the last
void     epaperFillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h);
bool     epaperShow(bool inverted);                      // refresh with what was drawn
```

- The drawing calls write into the framebuffer only and never touch the bus.
- `epaperShow()` is today's `refresh()` without the drawing: guard, invert if asked, bring
  up, both RAM planes, update, sleep, park. It declines on the same terms as today. A
  declined scene costs nothing, since the sketch draws a new one next time.
- The panel's size moves into `epaper.h` as `EPAPER_WIDTH` and `EPAPER_HEIGHT`, so the
  sketch's layout reads the driver's values instead of copying them.
- The line grid goes from the driver to the sketch: the side margin, the line pitch and the
  comment explaining them. The driver no longer lays anything out.
- *Alternative: give `epaperShowLines()` per-line attributes (large, rule above).*
  Rejected: a value and its unit need two fonts in one row, and every new layout would need
  another attribute in the driver.
- *Alternative: a graphics library (GxEPD2 with Adafruit GFX).* Rejected for the reason the
  driver gives at the top of `epaper.cpp`: a framebuffer and five commands need no library,
  and the driver brings the bus up and down on its own terms.

**A second font, rasterised at its own size rather than magnified.** The large digits are
DejaVu Sans Mono at em 40, made by `font.cpp`'s recipe with two differences:

- **The set.** It is the contiguous range `-` through `9`: 13 glyphs, `/` included. This
  keeps the lookup the same `c - first` as the text font. `/` descends 4 rows below the
  baseline, which leaves 4 empty rows under the digits. That is cheaper than a special case
  in the recipe.
- **The cell's width.** It is the advance, 24 px, not the ink box. Over this set the ink
  spans x = 2..22, so a cell cut to the ink would be 20 px wide and set the digits touching;
  cut at the advance, each digit keeps 2 px either side. Vertically the cell is the ink box
  over the set, as in `font.cpp`: 34 rows, with the baseline 30 rows down.
- **Storage.** 24 × 34 at 3 bytes per row is 102 bytes per glyph and 1326 for the set. It
  goes in `firmware/shared/font_digits.cpp`, with the recipe and the font's provenance in
  its header, as `font.cpp` has them.
- **Why em 40.** It is the largest size at which both values at their widest fit side by
  side with their units across the 378 px between the margins. The widest values are
  `-40.00` and `100.00`, six cells each. Twelve cells of 24 px plus `°C`, `%RH` and their
  4 px gaps come to 341 px of the 378, which leaves 33 px between the two columns. At em 44
  (26 px) that gap drops to at most 13 px and the columns run together. At em 40 the digits
  are 30 px tall, against 11 px in the text font.
- *Alternative: draw the 9 × 16 font at 2× or 3×.* Rejected for the reason in `font.h`:
  the glyph keeps its 144 pixels of shape, drawn as 2 px bars and staircase diagonals.

`font.h` describes both fonts with one descriptor, so the driver draws either with the same
loop:

```cpp
struct Font {
    const uint8_t *glyphs;
    uint8_t width;      // cell width, and the whole advance
    uint8_t height;     // cell height
    uint8_t row_bytes;  // (width + 7) / 8
    uint8_t baseline;   // rows from the top of the cell to the baseline
    char    first, last;
};
extern const Font FONT_TEXT;    // 9 x 16, ' ' to 0x7F, baseline 12
extern const Font FONT_DIGITS;  // 24 x 34, '-' to '9', baseline 30
static const char FONT_DEGREE_SIGN = 0x7F;  // the text font's degree sign
```

- **The degree sign.** The text font gains `°` (U+00B0), rasterised at em 15 by the same
  recipe. It is a 5 × 5 ring in rows 1–5 that fits inside the ASCII set's 9 × 16 box, so
  the other 95 glyphs come out unchanged. It is stored at 0x7F, right after `~`, which keeps
  the range contiguous and the lookup `c - first`. The sketch writes a unit as
  `FONT_DEGREE_SIGN` followed by `C`.
  - *Alternative: `°` as UTF-8 in the source.* Rejected: it is two bytes, and the drawing
    loop takes one byte per cell.
  - *Alternative: draw the ring with rectangles.* Rejected: the typeface's own glyph
    matches the text around it, and the recipe already makes it.

- **Characters a font does not carry.** Any character outside a font's range advances one
  blank cell. That is how a space works in the digit font. In the text font it replaces
  today's `?`: the sketch only formats printable ASCII and the degree sign, so the `?` has
  nothing to catch.
- **Table sizes.** Each table keeps a declared size built from its own constants, so a
  table of the wrong length stays a compile error, as `font.h` has it today.
- **Units on the digits' baseline.** A unit drawn in the text font sits on the digits'
  baseline at `y + FONT_DIGITS.baseline - FONT_TEXT.baseline`, read from the descriptors.

**The layout: transmitter on top, receiver below one rule.** The reading is where the eye
lands first, and the receiver's diagnostics sit below the rule. The text lines use the
existing pitch of 22 px from y = 6 and the 11 px side margin:

```
  y   font
  6   text    TX unit 0    packet 286    reset software
 34   digits    24.82 °C           24.84 %RH
 74   text    pack 4044 mV         heard in cycle 411
 96   text     14 B    RSSI -48 dBm    LQI 50
118   text     01 00 1E 01 00 00 03 07 B2 09 B4 09 CC 0F
143   rule    2 px, x = 11 to 389
154   text    RX EXPERIMENT                cycle 412
176   text    windows 412    heard 410    CRC bad 0
198   text    noise floor -104 dBm
220   text    rail 3.321 V          die 26.0 °C
242   text    vdd min 3290       max 3330 mV
264   text    up 2 h 17 m 4 s             USB connected
```

- **The digit row.** The digits' ink has 13 px of clear space above it and 11 px below.
  Each value is right-aligned in a six-cell field, so the decimal point holds still as
  values change. The temperature field starts at x = 11 and the humidity field at x = 210.
  `°C` and `%RH` follow their fields 4 px later, in the text font on the digits' baseline.
  `°C` ends at x = 177, and `%RH` ends at x = 385.
- **The rule.** It is 2 px thick, with 13 px of clear space above it and 10 px below it.
  It replaces the rule under the old heading, because the scene no longer has a single
  heading. The last line's cell ends at y = 280, which leaves 20 px of the panel unused.
- **The rows that moved.**
  - "heard in cycle N" moves from its own line to the pack line, at column 21. That way it
    still fits at a six-digit cycle count.
  - Uptime and USB share the last line, with USB at column 28.
  - The die temperature reads `°C`, like the transmitter's.
  - The other lines keep today's text and columns.
- **Missing values.**
  - A packet without both SHT45 bits draws `--.--` in both fields, units kept.
  - A packet without the pack bit reads "no pack" in place of "pack N mV".
- **Before the first reading.**
  - The heading reads "TX no reading yet", and the digit row shows `--.--`.
  - Three text lines describe the listening schedule, built from `RX_WINDOW_MS`, `SLEEP_MS`
    and `CYCLE_INTERVAL_S` as today's four are.
- **Fit.** Every text line still fits 42 characters at its widest values: counters and
  cycles to six digits, unit 255, reset reason "software" or "watchdog", pack 65535 mV,
  die temperature -40.0 °C, uptime to 8760 h.
- *Alternative: receiver on top, in today's order.* Rejected: the reading would sit in the
  middle of the panel, under the diagnostics.
- *Alternative: transmitter on the left, receiver on the right.* Rejected: 21 columns per
  side cannot hold the hex line or the 40-character lines.
- *Alternative: white-on-black bands as section headings.* Rejected: one rule separates
  the two sections with less ink, and it inverts cleanly with the rest of the scene.

**Two scenes, alternating.** `updateDisplay()` keeps one `bool`. It flips only when
`epaperShow()` returns true, so a declined refresh does not cost a step: readings on white,
then readings on black, and so on.

- **Removed.** `epaperShowBlank()` goes with the empty scenes.
- **Kept.** The reasoning about a background that turns over telling a redraw from a stall
  stays above `updateDisplay()`.
- **Rewritten.** The header's claim that "the all-black scene is the one a broken sequence
  cannot fake" now applies to the inverted text scene: it is mostly black, so a broken
  controller sequence cannot fake it either.
- *Alternative: drop the inversion as well.* Rejected: the request removes the empty
  screens only, and the inversion is what makes a stalled panel obvious.

## Risks / Trade-offs

- [No empty screen, so ghosting is no longer looked for] → Every refresh is a full update
  that writes both RAM planes. Task 1.2 records what the empty scenes showed while they
  ran.
- [The sketch can draw at any position, including off the panel] → `drawBlackPixel()`
  already drops pixels outside 400 × 300. A misplaced line is clipped, never written out of
  bounds.
- [The font is regenerated from a tool that is not in the repo] → The recipe is in the font
  file's header, and running it again on the text font reproduces `font.cpp` exactly. Pillow
  and matplotlib go in a throwaway virtual environment, not in the project.

## Migration Plan

`pio run -e experiments-rx` and `pio run -e tx` build on the Mac, and `pio test -e native`
still passes. Then the user uploads `experiments-rx` and runs the bench tasks; only the user
uploads to or resets a board. Rollback means reverting the change's commits. Nothing
persists on the device.
