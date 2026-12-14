# Design

## Context

See proposal.md for why. What exists:

- **`firmware/rx/main.cpp`** computes the period at boot as
  `receiverRefreshPeriodS(CYCLE_INTERVAL_S)`, then passes it to `watchdogStart()`,
  `receiverBegin()` and the boot log.
- **`receiverRefreshPeriodS()`** (`firmware/rx/receiver.cpp`) returns the longer of the
  cycle interval and `displayMinRefreshS()`. That function returns
  `EPAPER_MIN_REFRESH_MS / 1000`, and the host tests' fake returns 180.
- **`receiverStep()`** schedules each refresh one period after the previous refresh ended
  (`receiver.cpp`, after `displayShow()`). It does this whether or not the panel took the
  refresh.
- **`firmware/shared/epaper.cpp`**:
  - `epaperShow()` returns false without touching the panel while
    `epaperMsUntilRefreshAllowed()` is non-zero.
  - That function counts from `last_refresh_ms`, which is stamped when a refresh ends, or
    from boot.
  - It compares against the file-local `CONFIGURED_REFRESH_MS`. The working tree holds
    the user's uncommitted edit of that constant to 300 000. Its committed value is
    180 000.
- **`experiments-rx`** has no schedule of its own. It asks the driver every cycle and
  draws only when the driver allows a refresh.
- **`epaper.h`** includes `Arduino.h`. The `native` env compiles `receiver.cpp` but
  neither `display.cpp` nor `epaper.cpp`, so `receiver.h` cannot include `epaper.h`.

The requirement is in `specs/rx-display`. Its reasoning goes into
`_spec/receiver-display.md`, "When the Panel Refreshes", written by task 1. This document
covers only how the change builds it.

## Goals / Non-Goals

**Goals:**
- One constant sets how often the receiver refreshes. The driver checks only the panel's
  minimum, so it never declines a refresh the receiver scheduled.
- A period below the panel's minimum fails the build.

**Non-Goals:**
- No change to when a refresh may start relative to a listen or a search.
- No host test of the driver's check. The `native` env does not compile `epaper.cpp`.

## Decisions

### The period is `RECEIVER_REFRESH_PERIOD_S = 300`, in `firmware/rx/receiver.h`

- **Where it lives.** `receiver.h` is the receiver's own header, and `main.cpp` and the
  host tests already include it.
- **Its unit and name.** The receiver counts the period in seconds everywhere:
  `receiverBegin()`, `watchdogStart()` and the boot log. "Refresh period" is the specs'
  term.
- **The rename.** The user's request named the constant `CONFIGURED_REFRESH_MS`. The new
  name follows the receiver's units and vocabulary instead. The value is the same, 300 s.

Alternatives considered:

- **Keep the constant in `epaper.cpp` and expose it.** Rejected. The shared driver would
  hold a policy that only the receiver follows, while `tx` and `experiments-rx` compile it
  too. `experiments-rx` is meant to refresh as often as the panel allows, and its rate
  would then follow the receiver's.
- **`firmware/shared/interval.h`.** Rejected. That header holds what the transmitters and
  the receiver must agree on, and the refresh period is the receiver's alone.

### `main.cpp` holds the `static_assert`

`static_assert(RECEIVER_REFRESH_PERIOD_S * 1000 >= EPAPER_MIN_REFRESH_MS, …)` sits beside
the line that uses the period. `main.cpp` already includes both `receiver.h` and
`epaper.h`, and it compiles only in the `rx` env, so `pio run -e rx` checks it.

- `receiver.h` cannot hold the check, because it cannot include `epaper.h` (see Context).
- `display.cpp` could hold it, but it would have to start including `receiver.h` just for
  the check.

### `receiverRefreshPeriodS()` and `displayMinRefreshS()` go

Their only job was taking the longer of the cycle interval and the panel's minimum, and
the period no longer depends on either. The fake display loses `min_refresh_s` with them.

`receiverBegin()` keeps its period parameter. Two host tests pass a period shorter than any
real one, so that a refresh falls due inside the boot search, and the parameter is what
lets them do that.

### The driver checks `EPAPER_MIN_REFRESH_MS`

`epaperMsUntilRefreshAllowed()` compares against `EPAPER_MIN_REFRESH_MS`.
`CONFIGURED_REFRESH_MS`, its comment and its `static_assert` go. The sentence on why the
check sits in the driver moves to the check itself: it guards against a rule whose breach
destroys the panel.

The receiver counts its period from `refresh_end`, by the tick clock. The driver counts
its minimum from `last_refresh_ms`, by `millis()`, and stamps it a moment earlier. When
both values were 180 s, the two clocks had to agree to within that moment. At 300 s
against 180 s there are 120 s to spare.

### The cadence tests become one

- `checkRefreshesEvery()` runs once, at `RECEIVER_REFRESH_PERIOD_S`.
- The units' intervals come from `CYCLE_INTERVAL_S`, 30 s on the bench, so that one test
  is the spec's bench scenario: refreshes 300 s apart.
- The test of `receiverRefreshPeriodS()` goes with the function.
- Every other test that took the period from `receiverRefreshPeriodS(CYCLE_INTERVAL_S)`
  takes the constant instead.

## Risks / Trade-offs

- **After an upload on the bench, the first refresh comes 300 s after boot instead of
  180 s.** Accepted: the boot log prints the period.
- **The driver's check guards against a destructive failure, and no host test reaches
  it.** Its comparison goes back to `EPAPER_MIN_REFRESH_MS`, the constant it used before
  `CONFIGURED_REFRESH_MS` existed. On `rx` the receiver never schedules a refresh sooner
  than 300 s, so there the check is a backstop. A check that came out too strict would
  show as "NOT shown" in the log at the first refresh. That is visible in normal use and
  cheap to fix, so it earns no bench task.
- **The user's uncommitted `CONFIGURED_REFRESH_MS = 300000` edit.** Task 2 deletes that
  line, so the edit is superseded rather than merged. It is left out of every commit
  before then.
