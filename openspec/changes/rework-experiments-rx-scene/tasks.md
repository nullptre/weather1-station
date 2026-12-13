# Tasks

The user runs the bench tasks: they upload or reset the boards, then paste the serial output
back or report and photograph what the panel shows. Nothing here uploads to a board on its
own. `pio` is `~/.platformio/penv/bin/pio`; it is not on the shell's PATH. Every task leaves
the three builds passing, so each one can be its own commit.

## 1. Two scenes instead of four

- [x] 1.1 In `firmware/experiments-rx/src/main.cpp`, make `updateDisplay()` alternate the
  text scene between white and black, flipping only when the refresh succeeded. Delete
  `epaperShowBlank()` from `firmware/shared/epaper.h` and `epaper.cpp`. Rewrite the
  comments that describe the empty scenes, as design.md says:
  - the sketch's header comment: two scenes, and the inverted one is what a broken
    sequence cannot fake
  - the comment above `updateDisplay()`: keep the paragraph on telling a redraw from a
    stall, and drop the paragraph on the empty scenes

  Verify:
  - `pio run -e experiments-rx` and `pio run -e tx` build, and `pio test -e native` passes.
  - `grep -rn -i -e "epaperShowBlank" -e "four scenes" -e "empty scene" -e "blank" firmware/experiments-rx firmware/shared/epaper.*`
    finds nothing that describes the removed scenes.
- [ ] 1.2 Ask the user what the empty white and black scenes showed while they ran: any
  ghost of the text before them, or none. If they have an observation, add it as one line
  to `_spec/lessons-learned/experiments-rx-link-1213-bench.md`, which logs a run with those
  scenes in it. Verify the line is there, or that the user had nothing to record.

## 2. The digit font

- [ ] 2.1 In a throwaway virtual environment under the job's tmp directory, install
  Pillow and matplotlib. Then:
  - Run `font.cpp`'s recipe at em 15 and confirm it regenerates `FONT_DEJAVU_9X16` byte for
    byte.
  - Run the same recipe at em 40 over `-` through `9`, with the cell cut at the 24 px
    advance and the set's vertical ink box (design.md, "A second font").
  - Write the table to `firmware/shared/font_digits.cpp`, with each row's glyph in a
    comment, as `font.cpp` does. Its header carries the provenance (the DejaVu version
    actually used), the Bitstream Vera notice, and the recipe with its two differences from
    `font.cpp`'s.

  Verify:
  - The table is 13 glyphs × 34 rows × 3 bytes = 1326 bytes.
  - The comments show `-`, `.`, `/` and `0`–`9` resting on row 30.
  - The em 15 run matched `font.cpp` exactly.
- [ ] 2.2 With the same recipe at em 15, rasterise `°` (U+00B0) and append it to
  `FONT_DEJAVU_9X16` as the glyph for 0x7F, with its rows in comments like the rest.
  - In `font.cpp`'s header, add the degree sign to the recipe and the character range.
  - In `font.h`, set `FONT_LAST` to 0x7F and define `FONT_DEGREE_SIGN` (design.md, "The
    degree sign").

  Verify:
  - `git diff firmware/shared/font.cpp` adds the one glyph and the header lines, and changes
    none of the other 95 glyphs; the table is 96 × 32 = 3072 bytes.
  - `pio run -e experiments-rx` and `pio run -e tx` build, and `pio test -e native` passes.
- [ ] 2.3 In `firmware/shared/font.h`, add the `Font` descriptor and define `FONT_TEXT` and
  `FONT_DIGITS` (design.md). Each table keeps a declared size built from its own constants.
  Switch `drawChar()` in `epaper.cpp` to take a `const Font &`, so a character outside the
  font's range advances one blank cell. The text scene still draws exactly as before.
  Rewrite `font.h`'s header for two fonts: keep the reasoning for nine pixels, and add why
  the digit font is rasterised at em 40 rather than magnified.

  Verify:
  - `pio run -e experiments-rx` and `pio run -e tx` build, and `pio test -e native` passes.
  - `grep -rn -e FONT_WIDTH -e FONT_FIRST -e FONT_LAST firmware` finds only the text font's
    own constants, not uses that bypass the descriptor.

## 3. The drawing interface and the new scene

- [ ] 3.1 In `epaper.h` and `epaper.cpp`, add `epaperClear()`, `epaperDrawText()`,
  `epaperFillRect()` and `epaperShow()`, and move the panel size into the header as
  `EPAPER_WIDTH` and `EPAPER_HEIGHT` (design.md, "The sketch draws the scene"):
  - `epaperShow()` is today's `refresh()` minus the drawing.
  - `epaperShowLines()` stays for now, as a wrapper that draws its grid with the new calls
    and then calls `epaperShow()`, so the sketch does not change yet.
  - Update the header comments that name `epaperShowLines()` as the refresh call (the
    module overview's point 1, `epaperBegin()`) to name `epaperShow()`.

  Verify:
  - `pio run -e experiments-rx` and `pio run -e tx` build, and `pio test -e native` passes.
  - `git diff firmware/experiments-rx` is empty.
- [ ] 3.2 In `main.cpp`, draw the scene in design.md's layout with the new calls:
  - the transmitter section with the digit row, the rule, and the receiver section
  - `°C` after the transmitter's temperature and the die temperature
  - `--.--` for missing SHT45 values and before the first reading, and "no pack"
  - the three-line schedule text before the first reading

  The side margin, the line pitch and their comment move here from `epaper.cpp`. Then
  delete `epaperShowLines()`, `drawLine()`, the line grid constants and the heading rule
  from the driver. Rewrite the comment above the scene, which says the panel is 42 text
  columns in one font.

  Verify:
  - `pio run -e experiments-rx` and `pio run -e tx` build, and `pio test -e native` passes.
  - `grep -rn -e epaperShowLines -e SCENE_LINES -e MAX_LINES -e drawLine firmware` finds
    nothing.
  - Count each text line at its widest values (counters and cycles to six digits, unit 255,
    "watchdog", pack 65535 mV, die -40.0 °C, uptime to 8760 h): every line fits 42
    characters.
  - The digit row with `-40.00 °C` and `100.00 %RH` ends at x ≤ 389.

## 4. Bench verification

- [ ] 4.1 Bench, transmitter running on its 30 s interval, receiver on USB: upload
  `experiments-rx` and let it run through at least four refreshes, about 12 minutes. Paste
  the serial output around each refresh, and photograph one white and one black scene.
  Verify:
  - The refreshes alternate white and black, and no refresh is an empty screen.
  - Each refresh logs on serial about 180 s after the one before, and the update time is
    within the ~1.6 s update and ~1.9 s refresh the link run logged.
  - The panel matches design.md's layout, and no line is cut off.
  - Both temperatures read `°C`, with the degree sign drawn as a ring.
  - The large temperature and humidity match the serial line for the cycle named in
    "heard in cycle N".
- [ ] 4.2 Bench, transmitter off: reset the receiver and wait for its first refresh, about
  3 minutes. Photograph the panel. Verify it shows "TX no reading yet", `--.--` in both
  fields, and the three schedule lines uncut.

## Workflow follow-up

- Archive the change once the bench tasks pass. It carries no spec delta (`skip_specs:
  true`).
- Merge `rework-experiments-rx-scene` into `move-to-openspec`, as the earlier changes were.
