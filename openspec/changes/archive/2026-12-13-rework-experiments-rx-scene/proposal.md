# Proposal

## Why

The `experiments-rx` panel now shows the transmitter's reading, but it gets lost on the
screen. The temperature and humidity are one line of 9 × 16 text among eleven others, and
the transmitter's lines sit between the receiver's lines. Half the time the panel shows no
reading at all: two of the four scenes in each loop are an empty white or an empty black
screen.

## What Changes

- The two empty scenes go. The panel now alternates between two scenes, the readings on
  white and the same readings on black, one per refresh. The readings are on the panel at
  every refresh, not every other one.
- The transmitter's temperature and humidity are drawn in a large digit font, with digits
  30 px tall where today's text has digits 11 px tall. The units, `°C` and `%RH`, stay in
  the text font, on the same baseline. A value the packet leaves out, and every value before
  the first reading, reads `--.--`.
- The text font gains a degree sign, and both temperatures on the panel read `°C`: the
  transmitter's reading and the receiver's die temperature.
- The scene splits into two sections with a horizontal rule between them. The transmitter
  section is at the top: unit, packet number and reset reason, the large reading, pack
  voltage and the cycle it arrived in, the packet's length, RSSI and LQI, and the packet in
  hex. The receiver section is below the rule: header and cycle, window counters, noise
  floor, rail and die temperature, VDD range, uptime and USB.
- All other text stays in the existing 9 × 16 font. The new layout fits the 400 × 300 panel
  with room to spare, so no line needs a smaller font.
- The display driver changes from "draw these lines" to "draw a scene, then show it". The
  sketch draws text in either font at a pixel position, plus filled rectangles, and then
  asks for a refresh. The driver still enforces the 180 s rule, the deep sleep after every
  refresh and the parked pins, as it does today.

Out of scope: the production receiver's screen (`firmware/rx`), partial refresh, skipping a
refresh when the scene is unchanged, and any change to the radio, the packet format or the
serial log.

## Capabilities

### New Capabilities

None. `experiments-rx` is a bench experiment, not a capability of the system, so this
change sets `skip_specs: true`.

### Modified Capabilities

None. The receiver still follows `radio-packet` as it stands.

## Impact

- `firmware/experiments-rx/src/main.cpp`: the scene is redrawn in the new layout, and the
  refresh cycle drops from four scenes to two. The header comment changes with it, since it
  explains the empty scenes.
- `firmware/shared/epaper.h`, `epaper.cpp`: the drawing interface replaces
  `epaperShowLines()` and `epaperShowBlank()`. Nothing else calls either function:
  `firmware/rx` has no source yet. The line grid and its rule under the heading move out of
  the driver and into the sketch's layout.
- `firmware/shared/font.h`: describes two fonts instead of one, each with its glyph table,
  cell size and baseline.
- `firmware/shared/font.cpp`: one more glyph, `°`, rasterised by the same recipe and stored
  right after `~`, at 0x7F. The other 95 glyphs do not change.
- New `firmware/shared/font_digits.cpp`: DejaVu Sans Mono at em 40, rasterised by the same
  recipe as `font.cpp`. It covers `-` through `9`, in a 24 × 34 px cell, and takes about
  1.3 kB of flash.
- The `tx` and `native` builds are unaffected: neither compiles the display driver.
- No host tests: the change is in the panel driver and the experiment's sketch, and the
  native environment builds neither (`_spec/hardware-architecture.md` §21, "Host Tests
  Check the Logic, the Bench Checks the Hardware").
