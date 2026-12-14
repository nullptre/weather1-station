# Proposal

## Why

Two places decide how often the receiver's panel refreshes, and nothing keeps them equal.
The receiver schedules a refresh every refresh period, the cycle interval or 180 s,
whichever is longer. The shared e-paper driver declines any refresh that comes sooner than
its own `CONFIGURED_REFRESH_MS` after the last. When the driver's value is the longer one,
it declines every other refresh the receiver schedules. With the working tree's
`CONFIGURED_REFRESH_MS = 300000` at the bench's 30 s cycle, the panel would refresh about
every 360 s, while the boot log reports 180 s.

The user set the split on 2026-12-14: the receiver tries a refresh every configured
refresh period, and the driver only makes sure 180 s have passed since the last one.

## What Changes

- The receiver refreshes the panel once every 300 s, whatever the cycle interval.
  - In service, where the cycle interval is 300 s, nothing changes.
  - On the bench at 30 s, the panel refreshes every 300 s instead of 180 s, and the first
    refresh comes 300 s after boot instead of 180 s.
  - The watchdog, two refresh periods, times out after 600 s on the bench instead of 360 s.
- The refresh period becomes one receiver constant, set to 300 s. It replaces
  `CONFIGURED_REFRESH_MS` in the shared driver. A `static_assert` keeps it at or above the
  panel's 180 s minimum.
- The driver declines a refresh only within the panel's 180 s minimum
  (`EPAPER_MIN_REFRESH_MS`) of the last refresh or of boot. The receiver's period is
  longer, so the driver never declines a refresh the receiver scheduled. The driver's
  check still guards the panel against a refresh that comes too soon.
- `experiments-rx`, which refreshes whenever the driver allows, refreshes every 180 s.
  That was its rate before `CONFIGURED_REFRESH_MS` was raised, and it is what the driver's
  closing note says it should do.

Out of scope:

- the cycle interval, which stays 30 s on the bench;
- the panel's 180 s minimum and 24 h rules;
- when a refresh may start relative to the receiver's listens.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `rx-display`: "One refresh per refresh period" sets the period to 300 s instead of the
  cycle interval or 180 s. Its bench scenario changes to match.

## Impact

- `firmware/rx/receiver.h`, `receiver.cpp`: gain the refresh-period constant and lose
  `receiverRefreshPeriodS()`.
- `firmware/rx/display.h`, `display.cpp`: lose `displayMinRefreshS()`.
- `firmware/rx/main.cpp`: starts the watchdog and the receiver with the constant, and
  holds the `static_assert` that compares it with the panel's minimum.
- `firmware/shared/epaper.cpp`:
  - `CONFIGURED_REFRESH_MS` and its `static_assert` go;
  - the driver's check compares against `EPAPER_MIN_REFRESH_MS`;
  - the closing note on what a refresh costs names the receiver's period.
- `test/test_receiver/test_receiver.cpp`, `test/fakes/fake_display.cpp`, `test/fakes/fakes.h`:
  - the tests take the period from the constant;
  - the period test and the fake's minimum go;
  - the two cadence tests, at 30 s and at 300 s, become one.
- `_spec/receiver-display.md`, "When the Panel Refreshes": the period, and why the driver
  holds only the panel's minimum.
- Builds and tests: `rx`, `tx` and `experiments-rx` must build, and `pio test -e native`
  must pass. Those checks verify the change, with no bench task.
