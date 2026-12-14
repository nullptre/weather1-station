# Tasks

The work goes on a branch, `rx-owns-refresh-period`, off `move-to-openspec`. Its first
commit holds these planning artifacts, as the earlier changes' did.

- **No bench task.** The native tests, the `static_assert` and the builds verify the
  change. A driver check that came out too strict would show as "NOT shown" in the log, in
  normal use (design.md, "Risks / Trade-offs").
- **`pio`.** It is `~/.platformio/penv/bin/pio`, which is not on the shell's PATH.
- **Commits.** Each task leaves the `rx` build and the native tests passing, so each one
  can be its own commit.
  - The working tree holds the user's uncommitted `CONFIGURED_REFRESH_MS = 300000` edit in
    `firmware/shared/epaper.cpp`. Leave that file out of every commit before task 2.2,
    which deletes the line.

## 1. Reasoning in `_spec/`

- [ ] 1.1 In `_spec/receiver-display.md`, rewrite the first paragraph of "When the Panel
  Refreshes". It says:
  - **Once per refresh period, 300 s whatever the cycle interval, by the user's choice of
    2026-12-14.**
    - In service that is once per interval, one refresh per reading.
    - On the bench at 30 s, the panel refreshes at the service rate.
    - The first refresh falls one period after boot, and each later one a period after
      the last one ended.
  - **The receiver sets the period, and the panel driver checks only the 180 s minimum**
    (`hardware-architecture.md` §11). With one constant setting the cadence, the driver
    never declines a refresh the receiver scheduled. A driver interval longer than the
    receiver's period would make it decline every other refresh. The log would show only
    "NOT shown", and the cadence would halve.
  - `experiments-rx` has no schedule of its own, so it refreshes as often as the minimum
    allows.

  Read "This sizes the watchdog" against the 300 s period, and change it only if a
  sentence there stops being true.

  Verify:
  - `grep -n "whichever is longer" _spec/receiver-display.md` finds nothing.
  - `grep -n "## When the Panel Refreshes" _spec/receiver-display.md` still finds the
    heading the spec's `Reasoning:` line names.

## 2. The refresh period

- [ ] 2.1 Make the period a receiver constant, as design.md describes:
  - **`firmware/rx/receiver.h`** gains `RECEIVER_REFRESH_PERIOD_S = 300`. Its one-line
    comment points to `_spec/receiver-display.md`, "When the Panel Refreshes".
  - **`receiverRefreshPeriodS()`** goes from `receiver.h` and `receiver.cpp`.
  - **`displayMinRefreshS()`** goes from `display.h`, `display.cpp` and
    `test/fakes/fake_display.cpp`, and `min_refresh_s` goes from `test/fakes/fakes.h`.
  - **`firmware/rx/main.cpp`** starts the watchdog, the receiver and the boot log with the
    constant. Beside that line it holds
    `static_assert(RECEIVER_REFRESH_PERIOD_S * 1000 >= EPAPER_MIN_REFRESH_MS, …)`.
  - **`test/test_receiver/test_receiver.cpp`:**
    - Every `receiverRefreshPeriodS(…)` becomes the constant.
    - `test_the_refresh_period_is_the_interval_or_the_panels_minimum` goes.
    - The two cadence tests, at 180 s and at 300 s, become one,
      `test_refreshes_once_per_refresh_period`, which runs
      `checkRefreshesEvery(RECEIVER_REFRESH_PERIOD_S)`.
    - The `RUN_TEST` list matches.

  Verify:
  - `pio test -e native` passes and `pio run -e rx` builds.
  - `grep -rn "receiverRefreshPeriodS\|displayMinRefreshS\|min_refresh_s" firmware test`
    finds nothing.
  - Set the constant to 179 for a moment and see `pio run -e rx` fail on the
    `static_assert`, then revert.
- [ ] 2.2 In `firmware/shared/epaper.cpp`:
  - `CONFIGURED_REFRESH_MS`, its comment and its `static_assert` go. The user's
    uncommitted line goes with them.
  - `epaperMsUntilRefreshAllowed()` compares against `EPAPER_MIN_REFRESH_MS`. Its comment
    gains the sentence on why the check sits in the driver, with its pointer to
    `_spec/hardware-architecture.md` §11.
  - The closing note on what a refresh costs says that the receiver refreshes once per
    refresh period, 300 s, instead of once per cycle interval. Its pointer to "When the
    Panel Refreshes" stays.

  Verify:
  - `pio run -e rx`, `pio run -e tx` and `pio run -e experiments-rx` build, and
    `pio test -e native` passes.
  - `grep -rn "CONFIGURED_REFRESH" firmware` finds nothing.

## Workflow follow-up

- Archive the change once every task is done. Report it as verified by tests and builds,
  not as seen working on the panel.
