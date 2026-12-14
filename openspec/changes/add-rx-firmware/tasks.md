# Tasks

Bench tasks are run by the user: they upload or reset the boards and paste the serial
output, meter reading or what the panel shows back. Nothing here uploads to a board on its
own.

## 1. Reasoning in `_spec/`

- [x] 1.1 In `_spec/arrival-tracking.md`, add a section "The First Tracker — Nominal Period, Fixed Guard" after "Acquisition".
  - **The section opens with the tracker itself.** The receiver predicts each arrival as the last arrival plus (k+1) × the unit's nominal interval from the unit table, with no learned period. What that leaves is one interval's worth of the two crystals' offset, about 27 ms at worst per 300 s (§18). A fixed 100 ms guard covers it, and keeps covering it after k misses, because the window grows as (k+1) × 100 ms while the error grows as (k+1) × 27 ms. The period is not learned yet because a wrong estimate narrows a window wrongly, the one error that costs an acquisition. The arrival is the sync word's tick. Each residual is logged, which is the measurement *Sizing the Window* asks for before anything is tightened. GDO0 is still polled. The user chose predicted windows for the first receiver, correctness ahead of power, on 2026-12-14.
  - **Subsection "When a Listen Ends".** A listen ends at its end or when every unit it waits for is heard, never at a stray, CRC-failed or other unit's packet. The radio returns at the first sync word of any packet. Overlapping listens merge, because units cross every ~25 h. Packets are credited by unit ID. The log follows the listen, for the reason §19 "The Cycle in Firmware" gives for the transmitter's log.
  - **Subsection "Missing, Searching, Backing Off".** Three misses in a row start a search of one interval plus two guards, so a crossing or one lost packet never costs a search. A failed search backs off 1 h, then 4 h, then every 24 h, which is the escalation *Acquisition* requires. A unit heard in any listen is tracked again. A falling sequence number is logged as a reboot.
  - **Open Items and the reasoning index.** In Open Items, remove "Backoff schedule is not specified" and "Silence threshold", which the section now answers for the first tracker, and say in the guard item that the first tracker holds it at 100 ms. Add the new section and `receiver-display.md` to "Where the Reasoning Lives".
  - **Verify** that the three headings match the `Reasoning:` lines in `specs/rx-cycle` exactly: "The First Tracker", "When a Listen Ends", "Missing, Searching, Backing Off".
- [x] 1.2 Replace the ~4 ms, 20-byte airtime with the outdoor packet's real figure, and recompute what depends on it.
  - **The figure.** Take the byte count from the radio's configuration in `firmware/shared/cc1101.cpp`: preamble, sync word, length byte, the 14-byte payload in `_spec/lessons-learned/experiments-rx-link-1213-bench.md`, and the CRC. `add-tx-firmware` estimated 25 bytes, ~5.2 ms.
  - **`arrival-tracking.md`.** The term table, the guard table and its 3.8 µA sentence, the 23 ms crossover in "When to Merge Windows" and "Sizing the Window", and the duty-cycle open item.
  - **`hardware-architecture.md`.** §18 "One Window Per Arrival, Merged When They Collide" (text and table) and §20 "Regulatory".
  - **Verify** that `grep -n -E "~4 ms|20 bytes|20-byte|23 ms" _spec/*.md` returns nothing stale, and that no conclusion changes, only figures.
- [x] 1.3 Create `_spec/receiver-display.md`, "What the Receiver Shows". It opens with: the panel is the receiver's whole interface (§13, no status LED), and what it shows is the user's choice of 2026-12-14. Its sections:
  - **"The Large Reading — the Coldest Transmitter".** The rule. Why: a unit in sun or near a warm wall reads high. Humidity comes from the same unit, because a warmed sensor reads low and mixing would pair values from two different air samples. The two-interval freshness rule, because a dead unit's last cold reading would otherwise win forever. Both values must be present; a tie goes to the lower ID; the choice is made again at every refresh. No hysteresis yet: say what alternation would look like and that it is to be watched.
  - **"Resolution".** Temperature to 0.1 °C. Humidity as a whole percent, because of the SHT45's humidity accuracy; check the figure against Sensirion's SHT4x datasheet and cite it. Whole percent also frees width in the reading row. Humidity is clamped to 0–100 for display (§20).
  - **"The Diagnostics Table".** Rows, columns and the marker. The receiver's V is the regulated rail, which it can measure, not its pack, which it cannot (§12). The user chose to show it under the same label as the transmitters' pack voltage. USB/BAT. The noise floor stands as the receiver's signal. Age stands in for a "lost" state. The counters.
  - **"When the Panel Refreshes".** Once per max(cycle interval, 180 s) (§11). The scene changes every time, through age and uptime, so no unchanged-scene suppression. A refresh holds the shared SPI bus about 1.9 s (cite the 1 867 ms in the bench log), and up to its 20 s timeout, so it starts only with 5 s clear before the next listen and never inside a search. A 5 s gap always exists, because windows are under a second each, even at the bench's 30 s. This bounds the longest sleep at one refresh period, which sizes the watchdog at two. The 24 h rule follows.
  - **"Where the Reasoning Lives"**, a table.
  - **Verify** that the headings match the `Reasoning:` lines in `specs/rx-display` and `specs/rx-cycle` exactly.
- [x] 1.4 Point the existing reasoning at the new pieces.
  - **`hardware-architecture.md`.**
    - §7: the diagram's last step, "after the last arrival of the cycle: process measurements, update the display if necessary", becomes a refresh once per refresh period in a gap between windows, with a pointer to `receiver-display.md`.
    - §11: one line after the 180 s rule pointing to "When the Panel Refreshes".
    - §18: "once at the end of the cycle" becomes once per refresh period, in a gap between windows.
    - §23 "User interface": point to `receiver-display.md`.
  - **`devices.md`.** §3 "Display": one line pointing to `receiver-display.md` for what the panel shows.
  - **Verify** that `grep -rn -i "end of the cycle\|last arrival of the cycle" _spec` returns nothing, and that each edited passage reads as part of its file, in its neighbours' length and style.

## 2. Shared clock

- [x] 2.1 Create `firmware/shared/clock.{h,cpp}` per design.md "The clock and the watchdog move to `shared/`".
  - **Contents.** `Ticks`, `TICKS_PER_SECOND`, `clockNow()`, `clockSleepUntil(tick)`, `watchdogStart(period_s)` and `watchdogFeed()`, with an `Arduino.h`-free header. The comments point to `_spec/hardware-architecture.md` §19 "The Cycle in Firmware" for the watchdog's configuration and to `_spec/lessons-learned/time-is-counted-in-ticks.md` for the wrap.
  - **The transmitter.** Reduce `firmware/tx/schedule.{h,cpp}` to the deadlines and the transmit offset, built on `clock.h`. Rename the call sites in `firmware/tx/cycle.cpp`, `firmware/tx/main.cpp` and `test/test_cycle/test_cycle.cpp`.
  - **The fakes.** Split `test/fakes/fake_schedule.cpp` into `fake_clock.cpp` (clock and watchdog) and `fake_schedule.cpp` (deadlines), and update `fakes.h`.
  - **Verify** that `pio run -e tx` and `pio run -e experiments-rx` build, that `pio test -e native` passes with the same tests as before, and that `grep -rn "scheduleNow\|SCHEDULE_TICKS_PER_SECOND" firmware test` returns nothing.

## 3. Radio driver

- [ ] 3.1 Change `cc1101ReceiveWindow()` per design.md "The radio window ends at an absolute tick and reports the sync tick".
  - **The window.** It takes `until` as a tick and counts both waits in ticks.
  - **The sync tick.** It records `sync_tick` when GDO0 rises.
  - **Printing.** It prints nothing. A new `cc1101PrintRx(cycle, rx)` prints its former line plus the sync tick.
  - **The header comment** on polling points to `_spec/arrival-tracking.md` "The First Tracker" instead of saying a finished receiver sleeps on the interrupt.
  - **`experiments-rx`** computes `until` from its 25 s and calls `cc1101PrintRx()` after each window.
  - **Verify** that `pio run -e experiments-rx` and `pio run -e tx` build and `pio test -e native` passes.
- [ ] 3.2 Bench, `experiments-rx` with the changed driver, unit 0 transmitting at 30 s, USB attached: paste at least five consecutive windows. Verify each packet is still heard and decoded, the driver's line reads as before plus the sync tick, and consecutive sync ticks are 30 720 apart within a few ticks.

## 4. Tracker

- [ ] 4.1 Write `firmware/rx/tracker.{h,cpp}` per design.md "Unit states and the tracker".
  - **The module.** Pure, with `stdint.h` only. Constants in `tracker.h`, their comments pointing to `_spec/arrival-tracking.md` "The First Tracker".
  - **The build.** Add `+<rx/tracker.cpp>` and `-I firmware/rx` to `[env:native]`.
  - **`test/test_tracker`** covers every `rx-cycle` scenario the tracker decides:
    - the first window after an arrival, and after one miss;
    - the third miss starting a search, and two misses then a packet starting none;
    - the search's length;
    - boot planning every built unit and never an unbuilt one;
    - the backoff sequence 1 h, 4 h, 24 h, 24 h;
    - a unit heard during its backoff, and the backoff cleared;
    - two overlapping windows merged into one listen waiting for both;
    - a window inside a search;
    - a window wholly in the past counted as a miss;
    - the tick wrap between an arrival and the next window.
  - **Verify** that `pio test -e native` passes.

## 5. Scene

- [ ] 5.1 Write `firmware/rx/scene.{h,cpp}` per design.md "The panel".
  - **The module.** Pure. It covers:
    - the selection: candidates, freshness, the tie;
    - the placeholders;
    - the large row's strings: tenths, whole percent, the clamp;
    - the table rows: the transmitter rows with `--` and the marker, and the receiver row with V, noise floor, uptime and USB/BAT;
    - the counters line, and the age and uptime formats.
  - **The build.** Add `+<rx/scene.cpp>` to `[env:native]`.
  - **`test/test_scene`** covers every `rx-display` scenario that involves no hardware, plus every row at its widest values fitting 42 columns and an uptime of 50 days.
  - **Verify** that `pio test -e native` passes.

## 6. Receiver step

- [ ] 6.1 Build the seams and fakes the step needs.
  - **`epaper.h`** exposes the panel's minimum refresh interval as a public constant, replacing the private one in `epaper.cpp`.
  - **`firmware/rx/display.h`** is the `Arduino.h`-free seam: show a snapshot, and the panel's minimum interval.
  - **`test/fakes/fake_display.cpp`** records each refresh with its tick and advances the clock by a scripted duration.
  - **`test/fakes/fake_cc1101.cpp`** gains the scripted air per design.md "Host tests".
  - **Verify** that `pio run -e experiments-rx` builds and `pio test -e native` passes.
- [ ] 6.2 Write `firmware/rx/receiver.{h,cpp}` per design.md "One receiver step".
  - **The step.** It picks a listen or a refresh. A listen re-arms until its end or until its units are heard; it accepts by CRC, decode and built row, and credits by unit ID. The step feeds the watchdog, keeps the 64-bit uptime, and returns the report.
  - **The build.** Add `+<rx/receiver.cpp>` to `[env:native]`.
  - **`test/test_receiver`** covers:
    - a CRC-failed packet early in a window, with the unit's packet accepted later in it;
    - an unknown version, and an unbuilt row's unit ID, both discarded with no state change;
    - unit 0's packet in unit 1's window, credited to unit 0, with unit 1's window still open;
    - a crossing, with both packets accepted;
    - the arrival tick being the sync tick however long the read-out took;
    - the residual of +7 ticks in the report;
    - a sequence drop reported as a reboot with its reset reason;
    - a refresh due 2 s before a window starting after it, and a refresh due during a search starting after it;
    - refreshes every 180 s at a 30 s interval and every 300 s at 300 s, and none before 180 s after boot;
    - refreshes continuing through 24 h with nothing heard;
    - the watchdog fed within two refresh periods across a full search and a refresh;
    - uptime across the tick wrap.
  - **Verify** that `pio test -e native` passes.

## 7. Receiver firmware

- [ ] 7.1 Write `firmware/rx/display.cpp` and `firmware/rx/main.cpp`.
  - **`display.cpp`** reads the rail and USB from `telemetry`, composes the scene with `scene`, and draws it per design.md "The panel": the large row in `experiments-rx`'s field layout narrowed to whole percent, a rule, the table, the counters line. It shows the result with `epaperShow()`.
  - **`main.cpp` boot** follows design.md "Boot".
  - **`main.cpp` loop** runs one step and prints its report after it, in the forms the `rx-cycle` log requirements name: each arrival with its residual, each empty window, each search with the units found and not found and their next search, each reboot, and each refresh.
  - **Verify** that `pio run -e rx` builds, `pio test -e native` passes, and `grep -rn "Wire" firmware/rx` returns nothing.

## 8. Bench verification

- [ ] 8.1 Bench, receiver on USB running `rx`, unit 0 transmitting at 30 s, unit 1 not transmitting: paste the boot log and the first five minutes. Verify the boot search hears unit 0, runs its full length because unit 1 is silent, and logs unit 1's next search 1 h later. Verify unit 0 is then heard in its window every 30 s.
- [ ] 8.2 Bench, as 8.1: paste at least 30 consecutive arrivals of unit 0. Verify each is heard in its window, and that the residuals sit well inside ±103 ticks. Record them, with the conditions and their spread, as a measurement log in `_spec/lessons-learned/`, add it to that directory's README index, and point to it from "The First Tracker".
- [ ] 8.3 Bench: press unit 0's reset button while the receiver tracks it, and paste the log until it is tracked again. Verify three empty windows, then a search that hears it, a logged reboot with reset reason pin, and tracking resumed from the new arrival.
- [ ] 8.4 Bench: after the first refresh, describe or photograph the panel. Verify:
  - the large row shows unit 0's temperature, and its humidity as a whole percent;
  - TX0's row is marked, TX1's row is all `--`, and the RX row shows the rail voltage, the noise floor, the uptime and USB;
  - the counters line is present;
  - the log shows a refresh every 180 s, each starting at least 5 s before the next window, and none during a search.
- [ ] 8.5 Bench, both outdoor units transmitting (units 0 and 1, at 30 s and 31 s), for at least an hour. Verify:
  - the boot search ends as soon as both are heard;
  - both are tracked;
  - at least one crossing, about every 15 minutes, logs a merged listen in which both packets are accepted;
  - the large row shows the unit reading the lower temperature, and its row carries the marker.
- [ ] 8.6 Bench: with a temporary, uncommitted hang added after a few steps, verify the receiver resets within two refresh periods (360 s at the bench interval) and its next boot log gives the reset reason as the watchdog.
- [ ] 8.7 Bench: on the receiver's pack with USB disconnected, measure the current drawn between windows. Verify that, less the regulator's own quiescent current, it is within the 4.38 µA idle figure of `_spec/hardware-architecture.md` §16.3, and add the figure to 8.2's measurement log with its conditions.

## Workflow follow-up

- Archive the change once the bench tasks pass, so `rx-cycle` and `rx-display` land in `openspec/specs/`. Task 8.5 needs the second outdoor board and stays open until it is built.
- Merge `add-rx-firmware` into `move-to-openspec`, as the earlier changes were.
