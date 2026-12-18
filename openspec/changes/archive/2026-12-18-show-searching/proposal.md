# Proposal

## Why

When the receiver loses a transmitter, the panel does not say so. The unit's column keeps
its last values and only its age grows. Meanwhile the receiver listens for that unit only
at its scheduled searches, which today come every 24 h once the backoff has run its course.
The user wants to see at a glance which transmitter the receiver is searching for, to see
a search while it runs, and to have a unit that comes back found well within a day.

## What Changes

- At every refresh, each built transmitter the receiver is not tracking has its table
  column drawn inverted, in a box that reaches 2 px past the column's 6 characters. Not
  tracking means a search for the unit is running or due, or the unit is waiting out its
  backoff after a failed one. The box is in the opposite polarity to the table around it,
  so it holds when the background alternates. The user chose this on 2026-12-18 from
  rendered previews over three alternatives:
  - a `?` before the unit's ID;
  - the ID alone in a box;
  - the word `search` in place of the unit's °C.
- The box shows the state as of the refresh. It can be up to a refresh period late, and
  it never shows a search as it runs, because no refresh starts during one. The age stays
  as it is and still says how long the unit has been silent.
- While a search runs, the red LED flashes for 50 ms every 2 s. This is the real-time
  signal. The flashing is driven from inside the radio's wait for a sync word, so the
  radio keeps listening through it without a gap. The LED is off when the listen ends.
- A failed search backs off 1 h, then 4 h, then every 6 h, instead of ending at every
  24 h. A unit that comes back is found within 6 h. The cost is four searches a day for
  as long as a unit stays silent instead of one: 5.3 mAh a day instead of 1.3, on top of
  the receiver's normal 4.56 mAh a day.

Out of scope:
- showing when a unit's next search is due;
- refreshing the panel before or after a search;
- any indicator for a tracked unit that has missed one or two windows.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `rx-display`: the column of a transmitter the receiver is not tracking is drawn
  inverted.
- `rx-cycle`:
  - the backoff after a failed search ends at every 6 h instead of every 24 h;
  - the red LED flashes while a search runs.

## Impact

- `firmware/rx/tracker.h`: the backoff's last step becomes 6 h.
- `firmware/rx/scene.cpp` and `scene.h`: each unit says whether the receiver is tracking
  it, and the scene says which table columns are boxed.
- `firmware/rx/receiver.cpp`:
  - it gives the scene each unit's tracking state;
  - it flashes the red LED through a search, and turns it off when the listen ends.
- `firmware/shared/epaper.cpp` and `epaper.h`: a call that inverts a rectangle.
- `firmware/rx/display.cpp`: it draws the boxes.
- `firmware/shared/cc1101.cpp` and `cc1101.h`: `cc1101ReceiveWindow()` takes an optional
  function that it calls while it waits for a sync word. `experiments-rx` passes none.
- `firmware/rx/led.cpp` and `led.h` (new): the LED moves out of `main.cpp`, so that
  `receiver.cpp` can drive it and the host tests can fake it.
- `test/`:
  - the tracker test for the backoff, and new scene and receiver tests;
  - a fake LED;
  - the fake radio calls that function while it waits.
- `_spec/arrival-tracking.md`: "Acquisition" and "Missing, Searching, Backing Off".
- `_spec/receiver-display.md`: a new section on how a search shows, its opening
  paragraph, and the age's point in "The Diagnostics Table".
- Builds and tests: `rx`, `tx` and `experiments-rx` must build, since `firmware/shared/`
  changes, and `pio test -e native` must pass. There is no bench task.
