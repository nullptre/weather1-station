# Tasks

The work goes on a branch, `show-searching`, off `move-to-openspec`. Its first commit
holds these planning artifacts, as the earlier changes' did.

- **No bench task.** The tests, the `static_assert`s and the builds verify the change, and
  the box's look was settled from previews rendered with the real scene, fonts and layout
  arithmetic. Nothing here needs the user at the board
  (`.claude/rules/manual-checks-earn-their-place.md`; design.md, "Verification").
- **`pio`.** It is `~/.platformio/penv/bin/pio`, which is not on the shell's PATH.
- **Commits.** Every task leaves the `rx` build and the native tests passing, so each one
  can be its own commit. A task that touches `firmware/shared/` also leaves `tx` and
  `experiments-rx` building.

## 1. Reasoning in `_spec/`

- [x] 1.1 In `_spec/arrival-tracking.md`, "Acquisition", rewrite "Bound it, and back off
  between attempts". Keep the 20-minute search once an hour flattening the pack in 20
  days, which is why the backoff is bounded. Replace "Backoff must escalate to something
  like once per 24 h and stay there" with:
  - **The escalation ends at every 6 h, by the user's choice of 2026-12-18**, so a unit
    that comes back is found within 6 h rather than within a day.
  - **What it costs while a unit stays silent.** A search is the 5-minute row, 1.33 mAh.
    - Four a day add 5.3 mAh a day to the 4.56 mAh normal drain, about 2.2 times the
      normal rate. If the unit stayed silent for good, the 1.5-year pack would last about
      8 months.
    - Once a day would add 1.33 mAh, and the pack would last about 14 months.
    - The silent unit's column is boxed on the panel (`receiver-display.md`, *Showing a
      Search*), so in practice the cost lasts until someone notices.

  Compute the figures from the section's own numbers and
  `hardware-architecture.md` §16.6's 1.5 years.

  In "Missing, Searching, Backing Off":
  - "1 h, then 4 h, then every 24 h" becomes "then every 6 h".
  - "ending at once a day" becomes "ending at four a day".

  Verify:
  - `grep -n "24 h\|once a day\|once per 24" _spec/arrival-tracking.md` finds nothing
    about the backoff.
  - `grep -n "^## Acquisition\|^### Missing, Searching, Backing Off" _spec/arrival-tracking.md`
    finds the headings the spec's `Reasoning:` lines name.
- [x] 1.2 In `_spec/receiver-display.md`, add a section **"Showing a Search"** after "The
  Diagnostics Table". It says:
  - **A transmitter the receiver is not tracking has its column boxed**, in the opposite
    polarity to the table around it.
    - Not tracking means a search for the unit is running or due, or the unit is waiting
      out its backoff. That is the state in which a unit can be transmitting again and
      still not be shown until its next search (`arrival-tracking.md`, *Missing,
      Searching, Backing Off*).
    - A whole column reads from across the room, as the alternating background does.
    - The user chose it on 2026-12-18 from rendered previews over three alternatives: a
      `?` before the ID, the ID alone in a box, and `search` in place of the `°C` value.
  - **The box is as of the refresh.** It can be a refresh period late, and a running
    search never appears on the panel, because no refresh starts inside one (*When the
    Panel Refreshes*).
  - **The red LED shows a search as it runs.** It is lit for 50 ms every 2 s, counted
    from the listen's start, and is off when the listen ends.
    - It is the XIAO's own LED, so it helps where the board can be seen: on the bench, and
      at every boot, whose search runs a full interval.
    - It is driven from the radio's wait for a sync word. A receive call ends with the
      radio asleep, so a search cut into 2 s calls would leave gaps in which the packet it
      exists for is lost.

  In "The Diagnostics Table":
  - The bullet "The age stands in for a 'lost' state…" becomes: **The age says how long
    the unit has been silent**, and keeps growing. Whether the receiver still tracks the
    unit is the box (*Showing a Search*).

  In the opening paragraph:
  - "no status LED … on the panel or nowhere" becomes: no status LED of its own, so
    whatever a person should see is on the panel, apart from a search as it runs, which
    the XIAO's red LED shows (*Showing a Search*).

  Verify:
  - `grep -n "^## Showing a Search" _spec/receiver-display.md` finds the heading.
  - `grep -n "stands in for\|or nowhere" _spec/receiver-display.md` finds nothing.
  - The new section reads in its neighbours' length and style.

## 2. The backoff

- [x] 2.1 In `firmware/rx/tracker.h`, make the last step of `TRACKER_BACKOFF_S` 6 h:
  `{3600, 4 * 3600, 6 * 3600}`. Its comment already points to *Missing, Searching,
  Backing Off*.

  In `test/test_tracker/test_tracker.cpp`:
  - Rename `test_a_failed_search_backs_off_1_h_4_h_24_h_24_h` to `…_1_h_4_h_6_h_6_h`, with
    `waits` of 4 h, 6 h and 6 h.
  - Fix the comment "Lost again, it waits 1 h, not 24 h" to say 6 h.

  Verify:
  - `pio test -e native` passes and `pio run -e rx` builds.
  - `grep -rn "24 \* 3600\|24 \* HOUR\|24_h" firmware/rx test` finds nothing.

## 3. The boxed column

- [x] 3.1 In the scene, as design.md's "Which columns are boxed" says.
  - In `firmware/rx/scene.h`:
    - add `SceneUnit::searching`, true when the receiver is not tracking the unit;
    - add `SceneText::boxed`, a bit per table column;
    - add `static_assert(UNITS_BUILT <= 8, …)`;
    - point the comment to `_spec/receiver-display.md`, "Showing a Search".
  - In `firmware/rx/scene.cpp`, `sceneCompose()` sets column c's bit when the c-th built
    transmitter has `searching`.

  In `test/test_scene/test_scene.cpp`, assert `boxed` for:
  - a unit searched for, heard before: its bit is set and its values are shown;
  - a tracked unit: no bit;
  - a unit never heard and searched for: its bit is set and its column reads `--`;
  - both transmitters searched for: both bits;
  - `searching` on the unit that is not built: no bit beyond the built columns.

  Verify: `pio test -e native` passes and `pio run -e rx` builds.
- [ ] 3.2 In `firmware/rx/receiver.cpp`, have `refresh()` set `searching` for every built
  unit, heard or not, from `trackerUnit(u).state != UNIT_TRACKING`.

  In `test/test_receiver/test_receiver.cpp`, assert on the refresh's recorded input:
  - a unit the boot search did not find is `searching` and not `heard`;
  - a unit lost after three misses and a failed search is `searching`, with its last
    packet and age;
  - a tracked unit that has missed two windows is not `searching`;
  - a unit found again before the refresh is not `searching`.

  Verify: `pio test -e native` passes and `pio run -e rx` builds.
- [ ] 3.3 Draw the box, as design.md's "Drawing the box" says.
  - In `firmware/shared/epaper.h` and `epaper.cpp`, add `epaperInvertRect()`. It flips
    every pixel in the rectangle and drops pixels off the panel.
  - In `firmware/rx/display.cpp`:
    - after the text, invert each column whose `boxed` bit is set, from 2 px before its
      first character to 2 px past its sixth, and from one row above the header's cell to
      the last row of the `°C` line's cell;
    - add the `static_assert`s: twice the pad below `FONT_WIDTH`, and the pad and the row
      above within `BOX_MARGIN`;
    - point the comment to `_spec/receiver-display.md`, "Showing a Search".

  Verify:
  - `pio run -e rx`, `-e tx` and `-e experiments-rx` build, and `pio test -e native`
    passes.
  - Temporarily setting the pad to 5 fails the `rx` build on the gap assert. Revert
    afterwards.

## 4. The red LED

- [ ] 4.1 Move the LED out of `main.cpp`, as design.md's "The red LED" says.
  - Add `firmware/rx/led.h` and `led.cpp` with `ledSet(red, green, blue)`. It is
    `setLed()`, with its comment on `digitalWrite()`.
  - `main.cpp` calls it for the blue in `setup()` and for the green blink.
  - Add `test/fakes/fake_led.cpp`. It records every call with the clock's tick, and
    `fakesReset()` clears the record. Declare it in `fakes.h`.

  Verify:
  - `pio run -e rx` builds and `pio test -e native` passes.
  - `grep -n "digitalWrite(LED_" firmware/rx` finds only `led.cpp`.
- [ ] 4.2 Give `cc1101ReceiveWindow()` its optional `waiting` function.
  - In `firmware/shared/cc1101.h` and `cc1101.cpp`, it is called on every pass of the wait
    for the sync word, with the tick that pass read, and never in the wait for the packet's
    end.
  - Comment the local mechanism in a line: GDO0 is seen at most one pass later.
  - In `test/fakes/fake_cc1101.cpp`, when `waiting` is given, call it once per tick from
    the window's start to the sync tick or `until`, moving the clock with it.

  Verify:
  - `pio run -e rx`, `-e tx` and `-e experiments-rx` build.
  - `pio test -e native` passes with the existing receiver tests unchanged.
- [ ] 4.3 In `firmware/rx/receiver.cpp`, flash the red LED through a search.
  - Add `RECEIVER_FLASH_PERIOD`, 2048 ticks, and `RECEIVER_FLASH_LIT`, 51 ticks, to
    `receiver.h`, with a pointer to `_spec/receiver-display.md`, "Showing a Search".
  - `listen()` passes `searchFlash` when `l.searches` is not 0. `searchFlash` lights the
    LED for the first `RECEIVER_FLASH_LIT` ticks of every `RECEIVER_FLASH_PERIOD`,
    counted from `l.start`, and calls `ledSet()` only when the state changes.
  - `listen()` turns the LED off every time the radio call returns, before anything that
    can sleep.

  In `test/test_receiver/test_receiver.cpp`, with the fake LED's record:
  - A boot search that does not find unit 1 lights the red LED at its start and every
    2048 ticks after, for 51 ticks each, and leaves it off at its end.
  - When the searched unit is heard while the LED is lit, the LED is off when the listen
    ends.
  - Another unit's packet arrives while the LED is lit. The LED is off when the radio
    returns, and lights at the next flash due.
  - A window with no search never lights the red LED.

  Verify: `pio test -e native` passes and `pio run -e rx` builds.

## Workflow follow-up

- Archive the change once every task is done. Report it as verified by tests and builds,
  not as seen working on the panel or the LED.
- After archive, update the Purposes in `openspec/specs/`:
  - `rx-display/spec.md` names the box on the column of a transmitter the receiver is not
    tracking;
  - `rx-cycle/spec.md` names the red LED's flashes through a search.
