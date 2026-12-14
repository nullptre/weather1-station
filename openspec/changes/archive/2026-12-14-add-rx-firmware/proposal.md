# Proposal

## Why

The receiver runs only `experiments-rx`, a bench firmware that listens up to 25 s and
closes on the first packet of any kind. It cannot follow two units on 300 s and 301 s,
its window checks fail at the 300 s interval, and it keeps the radio in RX about
two-thirds of the time. The system needs a receiver that follows every built
transmitter on a predicted window, as `_spec/arrival-tracking.md` designs it, and shows
what they send. The user chose to keep predicted windows in this first version and to
put correctness ahead of power tuning (2026-12-14).

## What Changes

- New production receiver firmware in `firmware/rx/`, built by the existing `[env:rx]`.
- **Tracking.** The receiver follows each built unit in the unit table by predicting its
  next arrival from its last one plus its nominal interval, with a fixed 100 ms guard that
  widens with every missed packet. A boot search finds every unit. After three misses in
  a row a unit is searched again, and a search that fails is retried after 1 h, 4 h, then
  every 24 h. The period is not learned and the guard does not adapt in this version.
  Each arrival's residual against its prediction is logged as the evidence for doing so
  later.
- **Listening rules.** A listen ends only at its end or once every unit it waits for has
  been heard. A stray packet or a CRC failure does not end it. Listens that overlap merge
  into one. Every accepted packet goes to the unit named in it, whichever listen it landed
  in. All timing is in RTC ticks and holds across the 48.5-day wrap.
- **The panel.**
  - One large row shows the temperature and humidity of one transmitter: the one reading
    the lowest temperature among those heard recently, re-chosen at every refresh.
  - A table below has one row per built transmitter (pack voltage, RSSI, packet number,
    age, its own temperature) and one row for the receiver (rail voltage under the same
    "V" label, noise floor, uptime, USB or battery). The row shown large is marked.
  - A last line counts heard, missed and CRC-failed packets since boot.
- **Refresh timing.** The panel refreshes once per interval, never sooner than 180 s,
  always in a gap between windows, and never during a search.
- **Watchdog.** A watchdog runs through sleep, as on the transmitter.
- **Shared clock.** The tick clock and the watchdog move from `firmware/tx/schedule` into
  `firmware/shared/`, so both firmwares use one. The transmitter's behaviour is unchanged.
- **Radio driver.** The receive window is bounded by an absolute tick count instead of
  `millis()`, and it reports the tick at which the sync word arrived.
- **Host tests.** The tracker, the transmitter selection, the scene's text and the
  receiver's step are tested on the Mac against fakes, including the cases the bench
  cannot produce: crossings, the tick wrap, a dead transmitter and its backoff.
- **`_spec/`.** It gains the reasoning:
  - `arrival-tracking.md`: the first tracker, and the airtime figures revisited with the
    real 25-byte packet.
  - A new `receiver-display.md`: what the panel shows, the selection rule, and when the
    panel refreshes.

Out of scope, each for a later change:
- learning the period, adaptive guards, merging windows to save power, GDO2 carrier
  sense, sleeping on the GDO0 interrupt, Wake-on-Radio, temperature feed-forward;
- saving the tracking model in flash;
- skipping refreshes whose scene has not changed, and partial refresh;
- calibration, the USB command interface and pressure;
- retiring `experiments-rx`, which stays as the receiver's scratch firmware.

## Capabilities

### New Capabilities

- `rx-cycle`: what the receiver does from boot onward: which packets it accepts, how it
  searches for and tracks each transmitter, how listens begin and end, its backoff, its
  log, its watchdog and the low-power state between wakes.
- `rx-display`: what the receiver's panel shows and when it refreshes. This covers the
  transmitter shown large and how it is chosen, the diagnostics table, the resolution of
  each value, and the panel's refresh rules.

### Modified Capabilities

None. `radio-packet` already requires discarding a packet that fails the CRC, and the
clock's move to `shared/` does not change what `tx-cycle` requires.

## Impact

- **Code:**
  - new `firmware/rx/`;
  - new `firmware/shared/clock.{h,cpp}`, taken out of `firmware/tx/schedule.{h,cpp}`;
  - `firmware/tx/cycle.cpp`, `firmware/tx/main.cpp` and `test/test_cycle` follow the
    renamed clock calls;
  - `firmware/shared/cc1101.{h,cpp}`: window end as a tick, sync tick reported;
  - `firmware/experiments-rx/src/main.cpp`: one call adapts to the window's new end
    parameter.
- **Tests:** `test/fakes/` gains a clock fake split from `fake_schedule`, a scripted
  receive in `fake_cc1101`, and a display fake. New test suites cover the tracker, the
  scene and the receiver's step. `[env:native]` admits the receiver's pure modules.
- **Build:** `platformio.ini`'s `[env:native]` filter and include paths. `[env:rx]`
  already exists.
- **Hardware:** none. The receiver needs one upload; the transmitters need none.
- **`_spec/`:**
  - `arrival-tracking.md`: a new section, Open Items, and the airtime figures;
  - new `receiver-display.md`;
  - `hardware-architecture.md` §7, §11, §18 and §23, and `devices.md` §3, point to it;
  - §18 also gets the airtime figures.
