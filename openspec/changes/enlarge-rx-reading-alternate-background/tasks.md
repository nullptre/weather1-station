# Tasks

The work goes on a branch, `enlarge-rx-reading-alternate-background`, off `move-to-openspec`.
Its first commit holds these planning artifacts, as the earlier changes' did.

- **Bench tasks.** The user runs them: they upload or reset the board, then paste the serial
  output back or report and photograph what the panel shows. Nothing here uploads to a board
  on its own.
- **`pio`.** It is `~/.platformio/penv/bin/pio`, which is not on the shell's PATH.
- **Commits.** Every task leaves the `rx`, `experiments-rx` and `tx` builds and the native
  tests passing, so each one can be its own commit.

## 1. Reasoning in `_spec/`

- [x] 1.1 In `_spec/receiver-display.md`, add a section "How Large the Reading Is" after
  "Resolution". It says:
  - **One row, by the user's choice of 2026-12-14.** Stacking temperature over humidity
    would have made the digits about 53 px tall. The user kept them side by side.
  - **The width sets the size.** The row has to hold `-45.0°C` and `100%` across the 378 px
    between the margins. A DejaVu Sans Mono cell is about 0.6 em wide and 0.76 em tall, so
    the width caps the digits' height.
  - **The units are half the digits' height, top-aligned**, so the width they give up goes
    to the digits. They are not text-sized: on `experiments-rx`, 11 px units beside 30 px
    digits read as a footnote.
  - **Why the 12 px floor between the readings**, as design.md gives it.

  In "The Large Reading — the Coldest Transmitter", change "One row in the large reading
  font" to match.

  Verify:
  - `grep -n "How Large the Reading Is" _spec/receiver-display.md` finds the heading the
    spec's `Reasoning:` line names.
  - `grep -n "large reading font" _spec/receiver-display.md` finds nothing stale.
  - The section reads in its neighbours' length and style.
- [x] 1.2 In the same file, add a section "The Background Alternates" after "When the Panel
  Refreshes". It says:
  - **The reason, the user's of 2026-12-14.** The receiver has no status LED
    (`hardware-architecture.md` §12, §13). Its numbers move slowly, so a stalled screen
    still reads as plausible. A background that keeps turning over shows refreshes from
    across the room; the table's ages show it only up close.
  - **Only a refresh the panel took flips it.** A declined or failed one does not, so two
    refreshes in a row never look alike. The first after boot is black on white.
  - **It costs nothing.** The full-update waveform drives every pixel either way (`epaper.h`).

  Verify:
  - `grep -n "The Background Alternates" _spec/receiver-display.md` finds the heading the
    spec names.
  - The section reads as part of the file.

## 2. The fonts

- [x] 2.1 In a throwaway virtual environment under the job's tmp directory, install Pillow
  13.0.0 and matplotlib 3.11.2, the versions `font_reading.cpp` records. Run its recipe at
  em 50.

  Verify: the output matches `FONT_DEJAVU_30X38` byte for byte. If it does not, stop and
  report: the tools hint differently, and the new fonts would not be the same face as the
  old.
- [x] 2.2 Choose E by design.md's "How E is chosen". Run the recipe for the digit set at
  each candidate em and for the unit set at round(E/2). Take the largest E whose row
  leaves at least 12 px between `°C` and the humidity field. Then:
  - Write `firmware/shared/font_digits.cpp` (`-`, `.`, `0`–`9`, with the narrow point and
    an advance table) and `firmware/shared/font_units.cpp` (`%`, `C`, `°` stored for
    `FONT_DEGREE_SIGN`).
    - Each carries row comments showing the glyphs, as `font_reading.cpp` does.
    - Each header carries the provenance with the versions used, the Bitstream Vera notice,
      and the recipe's differences from `font_reading.cpp`: the set, the em, and for the
      digits the point.
    - Each defines its `Font`.
  - In `font.h`:
    - Add the `DIGITS_*` and `UNITS_*` constants, `DIGITS_POINT_ADVANCE` and the
      declarations, each list with its `static_assert`.
    - Extend the header from two fonts to four. Say the receiver draws its reading in the
      digit and unit pair, pointing to `_spec/receiver-display.md` "How Large the Reading
      Is". Keep the reading font described as `experiments-rx`'s.
  - Read the row comments. Check that both cells' top row is the round glyphs' overshoot
    (`0`, `C`), so drawing both at one y levels their tops. If either top lies elsewhere,
    add the offset to `font.h` as a constant.

  Verify:
  - Each table is glyphs × rows × row bytes.
  - The lists are `"-.0123456789"` and `"%C\x7F"`.
  - The `.` ink starts 3 px from its cell's left edge.
  - `pio run -e rx`, `-e experiments-rx` and `-e tx` build, and `pio test -e native`
    passes.
- [x] 2.3 In the job's tmp directory, render a 1:1 preview PNG of the reading row from the
  generated bitmaps, with display.cpp's arithmetic. Render `-45.0°C` with `100%`, and
  ` -2.2°C` with ` 46%`.

  Verify by viewing it:
  - The readings stay apart at their widest.
  - The units' tops are level with the digits'.
  - The units read as part of their values.

  Show the PNG to the user before task 3.

## 3. The panel

- [x] 3.1 In `firmware/rx/display.cpp`, lay out the reading row from `FONT_DIGITS` and
  `FONT_UNITS`, as design.md's "The fit and the layout as compile-time constants" says:
  - `HUMIDITY_X` is derived from `DIGITS_WIDTH` and `UNITS_WIDTH`.
  - A named 12 px minimum gap gets its `static_assert`.
  - `RULE_Y` derives from `DIGITS_HEIGHT`.
  - Rewrite the reading-row comment, which says "as in experiments-rx" and gives the old
    cells. Point it to `_spec/receiver-display.md` "How Large the Reading Is".

  Verify:
  - The three builds and the native tests pass.
  - Temporarily raising the minimum gap to 40 px fails the `rx` build on the new
    `static_assert`.
  - `grep -n "READING_WIDTH\|READING_HEIGHT\|FONT_READING" firmware/rx` finds nothing.
- [x] 3.2 In `displayShow()`, keep a file-static `inverted`, starting false. Pass it to
  `epaperShow()` and flip it only when that returns true, with a one-line comment pointing
  to `_spec/receiver-display.md` "The Background Alternates". Add the alternation to
  `display.h`'s comment on `displayShow()`.

  Verify: the three builds and the native tests pass.

## 4. Bench

- [ ] 4.1 Bench, by the user: upload the `rx` build (`pio run -e rx -t upload`) with unit 0
  transmitting. Watch the first two refreshes, about 180 s and 360 s after boot. Report or
  photograph each and paste the serial log.

  Verify:
  - The first refresh is black on white and the second white on black, margins included.
  - The reading row shows unit 0's temperature and humidity in the larger digits, with
    half-height units level with the digits' tops.
  - The rule, table and counters sit below the row with nothing clipped.
  - Both refreshes log about the 1867 ms of `_spec/lessons-learned/rx-firmware-1214-bench.md`.
  - If the units read as a footnote, return to 2.2 with a larger unit em.

  Record nothing in `_spec/lessons-learned/` unless a result contradicts design.md.

## Workflow follow-up

- Archive the change. The user skipped the bench check (4.1) on 2026-12-14 and took the change
  as working; an issue found later goes into a new change.
- After archive, extend `openspec/specs/rx-display/spec.md`'s Purpose to name the reading's
  layout and the alternating background.
