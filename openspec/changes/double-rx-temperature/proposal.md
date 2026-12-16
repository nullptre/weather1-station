# Proposal

## Why

On the receiver's panel the temperature and the humidity share one row of equal digits,
51 px tall, the largest at which both fit across the panel. The user wants the temperature
twice as large, and every temperature shown with its sign. At twice the size the
temperature alone fills the panel's width, so the humidity and the table have to move.

## What Changes

- The temperature's digits double to 80 × 102 px, DejaVu Sans Mono at em 134, by the
  user's choice of 2026-12-16. The temperature sits alone at the top left. Its round
  digits start 11 px below the top edge, matching the side margins.
- Its `°C` stays in today's unit font, which is now a quarter of the digits' height,
  top-aligned. It ends at x = 395: 6 px past the right margin, still on the panel. The
  user chose this from rendered previews over two alternatives:
  - the degree sign alone;
  - digits at 1.76× with `°C` at half their height.
  At 2× with `°C` at half height, the reading would need 422 px of the 378 between the
  margins, and the `C` would fall wholly off the panel.
- Every temperature carries its sign, in the large reading and in the table: `+` above
  zero, `−` below, and none on a value that rounds to `0.0`. In the large reading the
  minus is the minus sign U+2212, as wide as the plus and level with its bar.
- The humidity keeps its size and moves under the temperature, at the left margin. Its
  top is level with the table's header.
- The table turns vertical and sits beside the humidity, against the right margin,
  directly above the counters:
  - one column per built transmitter, headed `TX0` and `TX1`, then `RX`;
  - one row each for `V`, `dBm`, `pkt`, `age` and `°C`;
  - the marker becomes a `<` before the shown unit's ID.
- Each unit's column is 6 characters after one space:
  - The packet number's cap drops from 8 digits to 6.
  - The uptime reads `5h07m` below a day, `12d05h` below 100 days, and whole days after.
- The layout holds TX0, TX1 and RX only, by the user's choice. Marking a third
  transmitter built fails the `rx` build, so the change that builds the Indoor unit
  re-plans the layout.
- The counters line, the background pattern, the boxes and the alternating background
  stay as they are.

Out of scope:
- the Indoor unit's place on the panel;
- what the table and the counters report;
- the refresh schedule.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `rx-display`:
  - The large reading becomes the temperature at twice the humidity's size, stacked over
    the humidity.
  - Every temperature carries its sign.
  - The table turns from a row per unit into a column per unit, beside the humidity,
    with narrower caps.
  - A third built transmitter fails the build.

## Impact

- `firmware/shared/font_large.cpp` (new) and `font.h`: the temperature's digits, `+`,
  `−`, `.` and `0`–`9`, at 80 × 102 px. They take 13 260 bytes of flash.
  `font_digits.cpp` loses its decimal point, which nothing draws any more.
- `firmware/shared/units.h`: `UNITS` becomes `constexpr` and gains a compile-time count of
  the built units, so the layout can be checked against it.
- `firmware/rx/scene.cpp` and `scene.h`:
  - signed temperatures;
  - the vertical table's lines, with their widths as constants;
  - a 6-character uptime.
- `firmware/rx/display.cpp`:
  - the new placement;
  - `static_assert`s that keep the boxes apart and fail a third built transmitter.
- `test/test_scene/test_scene.cpp`: the table's and the uptime's strings change,
  temperatures are signed, and the widest-values test moves to the new caps.
- `_spec/receiver-display.md`:
  - "How Large the Reading Is" is rewritten;
  - "Resolution" gains the sign;
  - "The Diagnostics Table" gains the vertical table and its caps.
- Builds and tests: `rx`, `tx` and `experiments-rx` must build, since `firmware/shared/`
  changes, and `pio test -e native` must pass. There is no bench task.
