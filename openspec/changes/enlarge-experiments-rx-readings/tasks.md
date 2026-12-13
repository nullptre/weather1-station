# Tasks

The work goes on a branch, `enlarge-experiments-rx-readings`, off `move-to-openspec`. Its first
commit holds these planning artifacts, as the earlier changes' did.

- **Bench tasks.** The user runs them: they upload or reset the boards, then paste the serial
  output back or report and photograph what the panel shows. Nothing here uploads to a board
  on its own.
- **`pio`.** It is `~/.platformio/penv/bin/pio`, which is not on the shell's PATH.
- **Commits.** Every task leaves the three builds passing, so each one can be its own commit.

## 1. The descriptor: a character list and per-glyph advances

- [ ] 1.1 Change the `Font` descriptor in `firmware/shared/font.h` to design.md's shape:
  - `chars` replaces `first` and `last`, and `advances` is added.
  - The text font gets its list, `' '` through `'~'` and then `FONT_DEGREE_SIGN`. Have a script
    write the list, not a hand.
  - The digit font gets `"-./0123456789"`.
  - Both fonts keep `advances` null, and `FONT_FIRST` and `FONT_LAST` go.
  - Each list has a `static_assert` that its length equals its glyph count.
  - In `epaper.cpp`, `drawChar()` finds the character with `strchr()`, and `epaperDrawText()`
    advances by the glyph's advance, or by `width` when the font has no advance table or does
    not carry the character.
  - Update the descriptor's comment in `font.h` and `epaperDrawText()`'s comment in
    `epaper.h`. Both still describe a range of characters drawn one cell each.

  The scene still draws exactly as before. Verify:
  - `pio run -e experiments-rx` and `pio run -e tx` build, and `pio test -e native` passes.
  - `grep -rn -e FONT_FIRST -e FONT_LAST -e '\.first' -e '\.last' firmware` finds nothing.
  - A one-line script confirms that the text font's list is the 96 characters 0x20 through
    0x7F, in order.
  - `git diff firmware/shared/font.cpp firmware/shared/font_digits.cpp` changes no glyph
    bytes.

## 2. The reading font

- [ ] 2.1 In a throwaway virtual environment under the job's tmp directory, install Pillow.
  Take DejaVu Sans Mono from a matplotlib install. Then:
  - Run `font_digits.cpp`'s recipe at em 40 and confirm it regenerates `FONT_DEJAVU_24X34`
    byte for byte.
  - Run the recipe at em 50 over `%`, `-`, `.`, `0`–`9`, `C` and the degree sign
    (U+00B0, stored for code 0x7F). Follow design.md's "The reading font" and "The narrow
    decimal point":
    - Cut a 30 px cell at the advance, 38 rows high, with the baseline at row 37.
    - Move the `.` ink to 3 px from the cell's left edge, and give it an advance of
      `READING_POINT_ADVANCE`, 12 px.
  - Write the table to a new `firmware/shared/font_reading.cpp`, with each row's glyph in a
    comment, as `font_digits.cpp` does.
    - Its header carries the provenance, the Bitstream Vera notice, and the recipe with its
      differences from `font.cpp`'s: the set and its order, the cell cut at the advance, and
      the narrow point.
    - It also defines `FONT_READING`, with its character list and its advance table.
  - In `font.h`:
    - Add the `READING_*` constants, `READING_POINT_ADVANCE` and the table's declaration.
    - Describe `FONT_DEGREE_SIGN` as the degree sign's code in every font that carries one.
    - Extend the header for the third font: keep the reasons for nine pixels and for
      rasterising rather than magnifying, and add why em 50 and why the point is narrow
      (design.md).

  The digit font stays for now, so the scene does not change yet. Verify:
  - The em 40 run matched `font_digits.cpp` exactly.
  - The table is 15 glyphs × 38 rows × 4 bytes = 2280 bytes, and the list is
    `"%-.0123456789C\x7F"`.
  - The row comments show every glyph's ink within columns 1–29. Flat bottoms end on row 36,
    and `C` and the round digits overshoot into row 37. The `.` ink starts at column 3.
  - `pio run -e experiments-rx` and `pio run -e tx` build, and `pio test -e native` passes.

## 3. The scene

- [ ] 3.1 In `firmware/experiments-rx/src/main.cpp`, draw design.md's layout. Remove:
  - the hex line, `stats.reading_bytes` and its `memcpy`

  Add:
  - a tenths formatter with design.md's rounding
  - the reading row in `FONT_READING`, set at y = 41: five-character right-aligned fields,
    `°C` and `%` 4 px after them, and the humidity's x derived from the font constants
  - `--.-` for a missing value and before the first reading

  Move:
  - the pack line to y = 96 and the RSSI line to y = 118, leaving the rule at 143 and the
    receiver at 154
  - the schedule text before the first reading, onto design.md's two lines

  Rewrite the comments that describe the old scene:
  - the include comment for `font.h`
  - the stats comment that says the reading's bytes are kept
  - the scene comment's "digit row"
  - the reading-row constants and their clear-space figures

  Then delete `font_digits.cpp`, together with the digit font's constants, declaration and
  mentions in `font.h`'s header.

  Verify:
  - `pio run -e experiments-rx` and `pio run -e tx` build, and `pio test -e native` passes.
  - `grep -rn -i -e FONT_DIGITS -e 'DIGITS_' -e font_digits -e 24X34 -e reading_bytes -e 'digit row' -e 'digit font' firmware`
    finds nothing.
  - Compile the tenths formatter on the Mac in a throwaway harness under the job's tmp
    directory, not in the repo. It reads 2482 → `24.8`, 2485 → `24.9`, 2449 → `24.4`,
    -2455 → `-24.6`, -4 → `0.0`, -5 → `-0.1`, 0 → `0.0`, -4500 → `-45.0`, 13000 → `130.0`,
    -600 → `-6.0` and 11900 → `119.0`.
  - From the constants:
    - `-45.0°C` ends at x ≤ 207.
    - The humidity field starts at x = 223.
    - `119.0%` ends at x = 389.
  - Every text line fits 42 characters at its widest values, including both schedule lines
    with `CYCLE_INTERVAL_S` at three digits.

## 4. Bench verification

- [ ] 4.1 Bench, transmitter running on its 30 s interval, receiver on USB. The user uploads
  `experiments-rx` and lets it run through at least two refreshes, about 6 minutes. They paste
  the serial output around each refresh and photograph one white and one black scene. Verify:
  - The panel matches design.md's layout: no hex line, and no glyph cut off or touching its
    neighbour.
  - `°C` and `%` stand as tall as the digits, on the same baseline.
  - The decimal point sits close between the digits.
  - The large values are the serial line's hundredths, rounded to tenths, for the cycle named
    in "heard in cycle N".
  - The refreshes alternate white and black, `CONFIGURED_REFRESH_MS` apart (180 s), with the
    update time unchanged from the last bench run.
- [ ] 4.2 Bench, transmitter off. The user resets the receiver and waits for its first
  refresh, about 3 minutes, then photographs the panel. Verify:
  - It shows "TX no reading yet", `--.-°C` and `--.-%`.
  - The two schedule lines sit above the rule, uncut.

## Workflow follow-up

- Archive the change once the bench tasks pass. It carries no spec delta (`skip_specs: true`).
- Merge `enlarge-experiments-rx-readings` into `move-to-openspec`, as the earlier changes were.
