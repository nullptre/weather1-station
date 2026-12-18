# Design

## Context

See proposal.md for why. What exists:

- **`firmware/rx/tracker.h`** holds the backoff as `TRACKER_BACKOFF_S[] = {3600, 4 × 3600,
  24 × 3600}`. `trackerListenEnded()` takes the step at `failed_searches` and stops
  counting at the last step, so the last step repeats.
  `test_a_failed_search_backs_off_1_h_4_h_24_h_24_h` pins the steps.
- **A unit is `UNIT_TRACKING`, `UNIT_SEARCHING` or `UNIT_LOST`.**
  - A search starts in the step after it falls due, and a refresh never starts inside a
    search (`receiver.cpp`, `receiverStep()`).
  - So at a refresh, a built unit that is not `UNIT_TRACKING` is in practice
    `UNIT_LOST`: it is waiting out its backoff.
- **`firmware/rx/scene.cpp`** composes every string the panel shows.
  - `SceneUnit` carries `heard`, `packet`, `rssi_dbm` and `age_s`.
  - `sceneCompose()` appends one column per built transmitter in unit order, then the
    receiver's, into `SceneText::table`.
  - `receiver.cpp`'s `refresh()` fills `SceneInput` from the tracker, for built units
    that have been heard.
- **`firmware/rx/display.cpp`** draws in layers: the pattern, a blank box under each
  piece of text, then the text. `epaperShow(inverted)` flips the whole frame last for the
  alternate polarity. `epaper.h` offers `epaperFillRect()`, `epaperClearRect()`,
  `epaperDrawLine()` and `epaperDrawText()`. None of them inverts.
- **The LED is driven only from `firmware/rx/main.cpp`.**
  - `setLed()` drives the three active-LOW pins with `digitalWrite()`: blue through
    `setup()`, then green for ~100 ms after every step.
  - The variant's `initVariant()` makes them outputs, and nothing in `receiver.cpp`
    touches them.
- **`cc1101ReceiveWindow()`** (`firmware/shared/cc1101.cpp`) waits for the sync word in a
  loop that reads the tick and polls GDO0 at full CPU until `until`.
  - It then waits up to 52 ticks for the packet's end, reads it out, and puts the radio
    to SLEEP before it returns.
  - `receiver.cpp`'s `listen()` calls it again until the listen's end or until every unit
    it waits for is heard. `experiments-rx` calls it too.
- **The host tests' fake radio** (`test/fakes/fake_cc1101.cpp`) does not poll: it moves
  the clock straight to the next sync tick or to `until`.

The requirements are in `specs/rx-display` and `specs/rx-cycle`. Their reasoning goes into
`_spec/receiver-display.md`, "Showing a Search", and `_spec/arrival-tracking.md`,
"Acquisition" and "Missing, Searching, Backing Off", which task 1 writes. This document
covers only how the change builds them.

## Goals / Non-Goals

**Goals:**
- Which columns are boxed is decided in the scene, so the host tests pin it.
- The red LED never pauses the radio, and it is off whenever the radio call returns. That
  is held by host tests.

**Non-Goals:**
- No change to which units are searched, or when, apart from the backoff's last step.
- No host test of the box's pixels. The `native` env compiles neither `display.cpp` nor
  `epaper.cpp`, as before.
- No LED signal for a tracked unit that missed a window, nor for a lost unit between its
  searches.

## Decisions

### The backoff

**`TRACKER_BACKOFF_S` becomes `{3600, 4 × 3600, 6 × 3600}`.** The tracker already repeats
the last step, so no code changes. The test becomes `…_1_h_4_h_6_h_6_h`.

### Which columns are boxed

**`SceneUnit` gains `searching`:** true when the receiver is not tracking the unit.
- `refresh()` sets it for every built unit, heard or not, from
  `trackerUnit(u).state != UNIT_TRACKING`.
- It is false in a zero-initialised `SceneInput`, so existing scene tests and fakes keep
  their meaning.

**`SceneText` gains `boxed`, a bit per table column:** bit c for the c-th built
transmitter.
- `sceneCompose()` sets it as it appends that unit's column.
- The scene says columns rather than unit IDs because `display.cpp` places by column, and
  a unit that is not built has none. `display.cpp` then needs no copy of the scene's
  column order.
- A `static_assert` in `scene.h` keeps `UNITS_BUILT` within its 8 bits.

- *Alternative: `display.cpp` reads the tracker itself.* That would put the decision
  where the host tests cannot reach it.

### Drawing the box

**`epaper.h` gains `epaperInvertRect(x, y, w, h)`.** It flips every pixel in the
rectangle and drops the pixels off the panel, as the other calls do. It is
`invertFrame()` at the size of a rectangle.

**`display.cpp` inverts each boxed column after drawing the text, before `epaperShow()`:**
- x from 2 px before the column's first character to 2 px past its sixth;
- y from one row above the header's cell to the last row of the `°C` line's cell.

This is the geometry the user chose from the previews. The box covers the column's
header and its five values. `epaperShow()` flips the whole frame afterwards on alternate
refreshes, so the box is always the opposite polarity of the table around it.

**`static_assert`s hold the geometry:**
- Twice the 2 px pad is less than `FONT_WIDTH`. The fields are separated by one space, so
  two boxes never meet, and no box reaches a neighbour's character or the labels.
- The pad and the row above stay within `BOX_MARGIN`, so the box stays inside the table's
  cleared box.

- *Alternative: white text on a black fill.* That needs a second text routine. Inverting
  handles the text, the `--` placeholders and the polarity flip in one pass.
- *Alternatives the user saw rendered:* `?TX0`, the ID alone in a box, and `search` in
  place of the `°C` value.

### The red LED

**`firmware/rx/led.h` and `led.cpp` (new) hold `ledSet(red, green, blue)`.** It is
`main.cpp`'s `setLed()`, moved, with its comment on `digitalWrite()` over
`analogWrite()`. `main.cpp` calls it for the blue and the green, and `receiver.cpp` calls
it for the red. `test/fakes/fake_led.cpp` records each call with the clock's tick.

**`cc1101ReceiveWindow()` gains a third parameter, `void (*waiting)(Ticks now)`,
defaulting to null.**
- It is called on every pass of the loop that waits for the sync word, with the tick that
  pass read.
- It is not called in the wait for the packet's end or after it.
- `experiments-rx` is unchanged.
- A pass that calls it sees GDO0 rise at most one pass later: microseconds, against a
  tick of 977 µs.

**`listen()` passes `searchFlash` when the listen searches.**
- `searchFlash` lights the LED for the first `RECEIVER_FLASH_LIT` ticks of every
  `RECEIVER_FLASH_PERIOD`, counted from the listen's start: 51 ticks (49.8 ms) every 2048
  ticks (2 s). It calls `ledSet()` only when the state changes.
- `listen()` turns the LED off every time the radio call returns, before anything that
  could sleep. The next pass lights it again if a flash is still due. So the LED is never
  lit between radio calls, through a radio failure's sleep, or after the listen, however
  the listen ends.
- The flashes count from the listen's start, so they keep their 2 s rhythm across the
  re-arms after a packet.

**The fake radio calls `waiting` once per tick** from its start to the sync tick or to
`until`, moving the clock as it goes, where it now jumps. That is what the real driver's
loop does, at the tick's grain. A search is 1024 calls per second of its length, which is
quick on the host.

- *Alternative: cut the search into 2 s receive calls and flash between them.* Every call
  ends with the radio in SLEEP, so each cut leaves a gap in which a sync word is lost. The
  search could miss the one packet it exists for.
- *Alternative: a hardware timer or PWM blinks the LED with no code in the loop.* That is
  another peripheral to start and reliably stop around every listen. A running PWM keeps
  the 16 MHz clock requested through sleep
  (`_spec/lessons-learned/power-budget-and-onboard-telemetry.md` §2). The CPU is already
  polling at full speed through the whole search.
- *Alternative: flash from `main.cpp`.* It runs only between steps, never inside a listen,
  and the host tests do not compile it.

### Verification

**The change has no bench task** (`.claude/rules/manual-checks-earn-their-place.md`).

**The serious failure is an LED left lit.** It would add its whole current to a receiver
that averages about 190 µA. The LED may not show through the case, so nobody would
notice. Host tests guard it, not the bench.

**Host tests:**
- *Tracker:* the backoff runs 1 h, 4 h, 6 h, 6 h.
- *Scene:* the `boxed` bits:
  - a unit searched for;
  - a tracked unit;
  - a unit never heard and searched for;
  - both units searched for;
  - only built units have columns.
- *Receiver, refresh input:* it marks `searching` for a unit lost after a failed search
  and for one the boot search did not find. It leaves it clear for a tracked unit with two
  misses.
- *Receiver, red LED:*
  - Through a full search, it is lit at the start and every 2048 ticks, for 51 ticks
    each, and is off at the end.
  - It is off when the searched unit is heard while it is lit.
  - It is never lit through a window that has no search.
  - It is off after every return from the radio.

**Builds and asserts:** `static_assert`s hold the box's geometry. `rx`, `tx` and
`experiments-rx` build.

**The look** was settled from previews rendered with the real scene, fonts and layout
arithmetic. The user chose the boxed column on 2026-12-18.

**A flash that broke a search** would show at the next boot as a unit "not found" by the
boot search. That is normal use, and it could be fixed in a follow-up.

## Risks / Trade-offs

- **The box can lag the tracker by a refresh period, and never shows a search while it
  runs.** → The red LED shows a search in real time. The user accepted the lag.
- **Every 6 h costs four searches a day while a unit stays silent.** → The figures and the
  user's choice go into `_spec/arrival-tracking.md`, "Acquisition". The silent unit's
  column is boxed, so it gets noticed.
- **The LED's current is unmeasured, and the LED may not show through the case.** → It is
  lit 2.5 % of a search, and only during searches.
- **A value past 6 characters takes the space before it** and sits partly outside its box.
  → It is the existing overflow rule, and an 8-digit packet number takes 347 days at the
  bench interval of 30 s.
- **On the bench TX1 is not transmitting.** → Its column stays boxed, and every 6 h a
  search of one interval flashes red. That is the feature working.

## Migration Plan

Reflash the receiver with the `rx` build. There is no state to migrate. To roll back,
revert the change and reflash.
