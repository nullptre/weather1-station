# Design

## Context

See proposal.md for why. What exists:

- **`firmware/experiments-rx/`** proves the receiver's hardware path: the radio woken and
  returned to SLEEP on every path, a packet decoded with the shared codec, the scene
  drawn with both fonts, the panel slept and parked, the flash in deep power-down and the
  Sense rails grounded. Its loop listens up to 25 s, closes on the first packet and sleeps
  10 s, and nothing in it is reusable as a schedule.
- **`cc1101ReceiveWindow()`** polls GDO0 and returns at the first sync word of any packet,
  a CRC failure or someone else's included. It times the window with `millis()` and prints
  a line per window.
- **`epaperShow()`** enforces the 180 s minimum (`MIN_REFRESH_MS`, private to
  `epaper.cpp`), and sleeps and parks the panel on every path. It holds SCK and MOSI for
  about 1.9 s, and up to its 20 s timeout on a failing panel.
- **`firmware/tx/schedule`** holds the tick type, the tick clock, the watchdog and the
  transmitter's deadlines in one module, faked as one in `test/fakes/fake_schedule.cpp`.
- **`[env:rx]`** already builds `shared/` plus a `firmware/rx/` that does not exist yet.

The requirements are in `specs/rx-cycle` and `specs/rx-display`. The reasoning behind them
is in `_spec/`, written there by section 1 of tasks.md. This document covers only how this
change builds them.

## Goals / Non-Goals

**Goals:**
- Every requirement in `specs/rx-cycle` and `specs/rx-display` that involves no hardware
  is host-tested on the Mac. That includes the cases the bench cannot produce yet:
  crossings, the tick wrap, a dead unit and its backoff, a stray packet early in a
  window, and a refresh that falls due just before a window.
- The radio and panel drivers keep their proven register sequences; only their API shape
  changes.
- The transmitter's behaviour and its host tests are unchanged by the clock's move.

**Non-Goals:**
- No FreeRTOS tasks beyond the core's `loop()` task, and no interrupts. GDO0 is still
  polled during a listen.
- No state survives a reboot; the boot search rebuilds it.
- No change to what `experiments-rx` does, only to the one call that the radio API
  change touches.

## Decisions

### Module layout

```
firmware/
  shared/
    clock.*        NEW, out of tx/schedule: Ticks, TICKS_PER_SECOND, clockNow(),
                   clockSleepUntil(tick), watchdogStart(period_s), watchdogFeed()
    cc1101.*       receive window ends at an absolute tick; Cc1101Rx gains sync_tick;
                   printing moves into cc1101PrintRx()
    epaper.*       the refresh minimum becomes a public constant
  tx/
    schedule.*     keeps D(n) and the transmit offset, built on clock.h
  rx/              NEW
    main.cpp       setup()/loop() shell: boot, begin() calls, print each step's report
    tracker.*      pure: every unit's state, the next listen, a listen's outcome
    receiver.*     one step: pick the next event, sleep to it, listen or refresh, feed
    scene.*        pure: the selection and every string the panel shows
    display.h      the seam the step refreshes through, free of Arduino.h
    display.cpp    board only: reads rail and USB, composes the scene, draws, shows
test/
  fakes/           fake_clock (split out of fake_schedule), fake_cc1101 gains a
                   scripted air, fake_display
  test_tracker/  test_scene/  test_receiver/
```

The receiver's file names are distinct from the transmitter's because `[env:native]`
puts both directories on one include path.

### The seam is the header, as on the transmitter

`receiver.cpp` includes only `clock.h`, `cc1101.h`, `display.h`, `tracker.h`, `packet.h`
and `units.h`, all free of `Arduino.h`. The board links the real `.cpp` behind each; the
native build links the fakes. Like `cycleRun()`, the step returns a report that `main.cpp`
prints, so nothing is printed inside a listen and the log follows it. This is the same
pattern, and the same rejection of injected interfaces, as `add-tx-firmware` used
(`_spec/hardware-architecture.md` §21).

### The clock and the watchdog move to `shared/`

`clock.h` takes `Ticks`, the tick rate (renamed `TICKS_PER_SECOND`), `clockNow()` (was
`scheduleNow()`), and `watchdogStart()`/`watchdogFeed()`. It adds
`clockSleepUntil(tick)`, which wraps `vTaskDelayUntil()` from a reference read in the same
call, and returns at once when the target has passed by signed difference.
`watchdogStart(period_s)` keeps its configuration (`SLEEP = Run`, `HALT = Pause`, timeout
two periods). The transmitter passes its interval and the receiver its refresh period.
`tx/schedule` keeps only the deadlines and the transmit offset, and its two call sites
and `test_cycle` follow the renames.

- *Alternative: a separate clock in `firmware/rx/`.* Rejected: a second `Ticks` and a
  second watchdog configuration to keep equal by hand, and two fakes of the same clock
  in one native build.

### The radio window ends at an absolute tick and reports the sync tick

`cc1101ReceiveWindow(cycle, until, out)` takes the tick at which the window must end.
Both of its waits, for the sync word and for the end of the packet, count ticks instead
of `millis()`. It records `out->sync_tick` when GDO0 rises; that tick is the arrival
time the tracker uses. It no longer prints. `cc1101PrintRx(cycle, rx)` prints the same
line, and `experiments-rx` calls it after each window and computes `until` from its
25 s.

- *Alternative: keep `window_ms` and recompute the remainder at every re-arm.* Rejected:
  each conversion between ms and ticks loses up to a tick, and `millis()` jumps at the
  48.5-day wrap (`_spec/lessons-learned/time-is-counted-in-ticks.md`).

A listen that must outlast a stray packet re-arms the window with the same `until`. The
driver stays a one-window primitive, and the listening rules live in `receiver.cpp`,
where they are host-tested.

### Unit states and the tracker

Every built unit starts in SEARCHING at boot.

```
state       packet heard, in any listen     its listen ends without it
---------   -----------------------------   ------------------------------------
SEARCHING   TRACKING, k = 0                 LOST; next search 1 h later
TRACKING    re-anchor on it, k = 0          k = k + 1; at k = 3, SEARCHING now
LOST        TRACKING, k = 0, backoff        not listened for; when its search
            cleared                         falls due, SEARCHING, and the wait
                                            after the next failure is 4 h, then
                                            24 h every time after that
```

Each unit holds:
- its state;
- its last arrival and sequence number;
- its miss count k;
- its next search tick and backoff step;
- the last accepted packet, with its RSSI and arrival tick, for the panel.

The tracker is pure. It takes ticks and accepted packets and returns the next listen,
whose window follows `specs/rx-cycle` "A predicted window per tracked unit".

**Planning the next listen.** The next listen is the earliest start among the tracked
units' windows and the searches that are due. Any other listen that starts before its
current end is folded in, and the end grows to the latest end. A merged listen waits for
every unit of every listen folded into it. A search starts at its due tick and lasts the
slowest searched unit's interval plus two guards.

**A window that has already passed.** A window whose end has passed before it could open
counts as a miss and is planned again. That keeps the schedule moving after a refresh
that ran to its 20 s timeout.

**Constants.** They live in `tracker.h` and their comments point to
`_spec/arrival-tracking.md` "The First Tracker":
- guard: 100 ms, as 103 ticks, rounded up;
- three misses before a search;
- backoff of 1 h, 4 h, 24 h.

### One receiver step

```
  wake  -> feed the watchdog, add (now - last wake) to the 64-bit uptime
  L = tracker's next listen;  R = next refresh due
  if R <= L.start and L.start - R >= 5 s:  sleep until R, refresh
  else:                                    sleep until L.start, listen:
      repeat until now >= L.end or every unit L waits for is heard:
          cc1101ReceiveWindow(until = L.end)
          packet accepted (CRC, decode, built row)  -> tracker: heard(unit, sync_tick)
          otherwise                                  -> count it, re-arm
      tracker: listen ended (misses, searches, backoffs)
  feed the watchdog; return the report
```

Because a listen runs to completion within one step, a refresh can never start inside a
search.

**The refresh period.** It is `max(CYCLE_INTERVAL_S, the panel's minimum)`. The minimum
stays owned by `epaper.cpp`: it becomes a public constant in `epaper.h`, and
`display.h` passes it on, so the receiver never restates 180.

**The first refresh.** It falls due one refresh period after boot. In service that is
after the boot search. Every later refresh falls due one period after the last.

**The watchdog.** It is fed on every wake and after every listen. The longest unfed
stretch is one sleep, which is at most one refresh period, or one search of at most one
interval plus two guards, plus a refresh. Both fit inside two refresh periods.

### The panel

`scene` turns a snapshot into strings:
- each unit's last packet and age;
- the receiver's rail voltage, USB flag, noise floor and uptime;
- the counters.

`display.cpp` reads the rail and USB from `telemetry`, builds the snapshot, asks `scene`
for the strings and draws them.

The layout:
- **The large row** reuses `experiments-rx`'s right-aligned fields in the 30 × 38 reading
  font, with the humidity field narrowed to whole percent.
- **A rule** follows it.
- **The table** is in the text font. Units sit in the header, which leaves every row well
  inside 42 columns:

  ```
        V     dBm  packet   age    °C
  TX0   4.03   -21  123456  45 s  -12.3 <
  TX1   4.01   -37  123001   2 m   -9.8
  RX    3.32  -104  12d 03h  USB
  ```

- **A last line** gives `heard 2880   missed 3   CRC bad 0`.

The formats:
- **Ages:** seconds below 2 min, minutes below 2 h, hours below 2 days, then days.
- **Uptime:** `<h>h <mm>m` below a day, then `<d>d <hh>h`.
- **Voltages:** volts to two decimals.
- **Never sent:** `--`.

Selection and every string are host-tested; only the drawing is checked on the bench.

### Boot

`main.cpp` runs, in order:
1. Sense rails grounded, LEDs off, the blue boot indication while `setup()` runs, as in
   `experiments-rx`;
2. the serial wait, only while USB power is present (bounded, 5 s, as on the transmitter);
3. telemetry;
4. the flash identified and put in deep power-down;
5. the radio configured and put to SLEEP;
6. the panel checked and parked;
7. the watchdog started with the refresh period;
8. every built unit set to SEARCHING with its search due now.

The first step therefore starts the boot search. Unbuilt rows are never planned.

### Host tests

- **`[env:native]`** admits `rx/tracker.cpp`, `rx/scene.cpp` and `rx/receiver.cpp`, and
  adds `-I firmware/rx`.
- **`fake_clock`** is the shared clock `fake_schedule` used to keep to itself.
- **`fake_cc1101`** gains a scripted air: packets with a sync tick, bytes and a CRC flag.
  A window returns the first packet whose sync tick falls inside it, and advances the
  clock past its air time. A packet whose sync tick falls while no window is open is
  lost, which is how a refresh's deafness shows.
- **`fake_display`** records each refresh and its tick, and advances the clock by a
  scripted duration.

## Risks / Trade-offs

- **[A unit's arrivals vary by more than the guard]** → The residual log shows it on the
  bench first; the miss path widens the window; the guard is one constant.
- **[A refresh that times out blinds the radio for up to 20 s]** → It happens only on a
  failing panel. A window it swallows counts as a miss, and three in a row start a
  search.
- **[The CPU polls GDO0 at about 5 mA through every listen]** → That is about 7 µA
  averaged at this guard. Searches cost more; sleeping on the GDO0 interrupt is a later
  change.
- **[A packet starting within the few milliseconds of a re-arm after a stray packet is
  lost]** → It costs one packet, and the miss path absorbs it.
- **[A rebooted transmitter is off the panel for about three intervals plus a search]**
  → That is the design (`_spec/arrival-tracking.md`, "Failure Modes That Must Be
  Handled"). The age column shows it.
- **[A dead transmitter costs one search per day on the battery]** → `_spec/arrival-tracking.md`
  "Acquisition" accepts this; changing its cells ends it.
- **[Only TX0 exists on the bench]** → TX1's boot search fails every boot and backs off,
  which exercises that path on the bench. Two-unit behaviour is host-tested until the
  second board is built.
- **[The large row alternates between units whose temperatures are within a tenth]** →
  It is watched once both units run. No hysteresis yet
  (`_spec/receiver-display.md`).
- **[The radio API change touches `experiments-rx`]** → It is one call site, built in the
  same task.
- **[Fakes encode our beliefs about the hardware]** → Driver timing, the sync tick, the
  panel's look and idle current are bench tasks.

## Migration Plan

1. Write the `_spec/` reasoning.
2. Move the clock, and confirm the transmitter's build and tests are unchanged.
3. Change the radio driver, keeping `experiments-rx` building.
4. Build the receiver's pure modules, its step and its shell against host tests.
5. The user flashes the receiver with `rx` and runs the bench tasks.

The transmitters need no reflash. Rollback is reflashing `experiments-rx`, which stays in
the tree.
