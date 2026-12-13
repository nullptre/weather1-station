# Design

## Context

See proposal.md for why. What exists: `firmware/experiments-tx/` proves every
driver the transmitter needs on the bench — SHT45 behind the D3 rail switch,
the pack divider on D1, the CC1101 sent to SLEEP on every path, the QSPI flash
in deep power-down, the Sense chips' rails grounded. `firmware/shared/` holds
the radio, flash, telemetry and Sense modules that every firmware links.
`platformio.ini` already declares `[env:tx]` over `firmware/shared` and a
`firmware/tx/` that does not exist yet.

The requirements are in `specs/tx-cycle` and `specs/radio-packet`; the
reasoning behind them is in `_spec/` (each requirement's `Reasoning:` line).
This document covers only how this change builds them.

## Goals / Non-Goals

**Goals:**
- The cycle's logic runs unchanged on the board and on the Mac, against real
  drivers or fakes, so its requirements are host-tested.
- The drivers' proven register sequences stay as they are; only their API
  shape changes.
- Nothing USB does can move the transmit instant.

**Non-Goals:**
- No FreeRTOS tasks beyond the core's `loop()` task.
- No general sensor layer: one sensor, called directly
  (`_spec/hardware-architecture.md` §8 still holds — each driver is probed at
  boot).
- No change to `experiments-rx` beyond what keeps it compiling.

## Decisions

### Module layout

```
firmware/
  shared/        every firmware
    cc1101.*       + cc1101Send(payload, len); cc1101Begin(patable0 = 0 dBm)
    packet.*       NEW, pure: encode/decode, reset-reason codes
    interval.h     NEW: the cycle interval every firmware uses
    flash.*  sense.*  telemetry.*      unchanged
  tx/            production transmitter
    main.cpp       setup()/loop() shell: boot, begin() calls, print reports
    cycle.*        one cycle: wait, measure, build, wait, send, feed
    schedule.*     tick deadlines and the watchdog (FreeRTOS + WDT registers)
    convert.*      pure: SHT45 words -> 0.01 units, ADC counts -> mV,
                   RESETREAS -> reset-reason code
    unit_config.h  the one {unit id 0, interval.h's interval, 0 dBm} constant
    sht45.*  pack.*  from experiments-tx, returning values
test/
  fakes/         fake_cc1101, fake_sht45, fake_pack, fake_schedule
  test_packet/  test_convert/  test_cycle/
```

`sht45` and `pack` live in `tx/`, not `shared/`, because a receiver must
never bring up I²C (`_spec/hardware-architecture.md` §21).
`cc1101SendRandomPacket()` goes together with `experiments-tx`, its only
caller; `cc1101ReceiveWindow()` stays for `experiments-rx`. The `patable0` parameter defaults to today's 0 dBm so the
receiver's call is unchanged; the unit configuration supplies it on the
transmitter.

### The seam is the header, the fake is chosen at link time

`cycle.cpp` includes only `cc1101.h`, `sht45.h`, `pack.h`, `schedule.h`,
`packet.h`, `convert.h` and `unit_config.h`. The board build links the real
`.cpp` behind each; the native build links `test/fakes/` instead. This needs:

- those headers to include `<stdint.h>`/`<stddef.h>`, never `Arduino.h` — the
  `.cpp` files keep including it;
- `schedule.h` to use its own `uint32_t` tick type, so FreeRTOS never appears
  in the cycle;
- per-cycle driver calls to return results and print nothing (boot-time
  `...Begin()` calls may still print, before the first deadline);
- `cycleRun()` to return a report (readings, transmit outcome, measurement
  duration in ticks, overrun) that `main.cpp` prints after the transmission.

Alternative considered: abstract classes injected into the cycle, with
GoogleMock. Rejected: it rewrites C-style modules as classes to serve six small
interfaces, and adds a framework a hand-written fake does not need
(`_spec/hardware-architecture.md` §21).

### Schedule: `vTaskDelayUntil` from a reference, never `vTaskDelay` from now

`schedule.cpp` keeps the anchor. Waiting for D(n) is `vTaskDelayUntil(&anchor,
interval)`; waiting for the transmit instant is `vTaskDelayUntil(&copy,
OFFSET)` on a copy set to D(n). Both compute the wake tick from a reference,
not from a tick count read just before sleeping, so no tick can slip in
between. Overrun is detected before the second wait by the signed difference
`(int32_t)(D(n) + OFFSET - now)`, which stays correct across the tick wrap; the
FreeRTOS on this core returns nothing that would say so
(`_spec/lessons-learned/time-is-counted-in-ticks.md`).

`OFFSET` starts at 64 ticks (62.5 ms) against a worst-case measurement path of
roughly 35 ms — rail settle 10 ms, conversion 12 ms, up to four 2 ms retries,
bus traffic. The report carries each cycle's measurement duration, so the
margin is visible in every bench log; the value is fixed from those logs.

### Watchdog

Configured at the end of `setup()`: `CONFIG.SLEEP = Run`, `CONFIG.HALT =
Pause`, `CRV = 2 × interval × 32768 − 1` (19,660,799 at 300 s), one reload
register, started. `cycleRun()` feeds it after `cc1101Send()` has returned,
whatever it returned. Why it is configured this way:
`_spec/hardware-architecture.md` §19.

### Boot

`main.cpp` runs, in order: Sense rails grounded, LED pins off; wait for a
serial monitor only while USB power is present (bounded, 5 s); telemetry
(ADC set-up, reset reason latched by the core); pack; flash identified and sent
to deep power-down; radio configured with the unit's output power and sent to
SLEEP; SHT45 probed with its rail off again; watchdog started. D(0) is the
tick at which the first cycle starts, after the version banner the core prints
once `setup()` returns at `CFG_DEBUG=1`. The first wait is then D(0) + OFFSET,
so the first packet leaves right after boot.

### Host tests

`[env:native]`: `platform = native`, `test_framework = unity`,
`test_build_src = yes` with a `build_src_filter` that admits only the pure and
cycle modules (`shared/packet.cpp`, `tx/convert.cpp`, `tx/cycle.cpp`), plus the
fakes. Pure modules use fixed-width types only: `long` is 64 bits on the Mac
and 32 on the nRF52, and plain `char` is signed on one and unsigned on the
other.

The board environments currently inherit from a common `[env]`, which the
native environment would inherit too — the Seeed platform, the board, the
Arduino framework and SPIFlash. They move to a named section that each board
environment `extends`.

`fake_schedule` is a clock: waits advance it to their target unless the target
has passed, and the other fakes advance it by a scripted duration. A test can
then say "the SHT45 took 40 ticks; the radio was asked to send at D(n) +
OFFSET", or start the clock at `0xFFFFFF00` and run through the wrap.

## Risks / Trade-offs

- [Fakes encode our beliefs about the hardware] → Driver behaviour, idle
  current and timing are bench tasks, not host tests; a fake changes whenever
  the bench contradicts it.
- [Whether the watchdog keeps running into the bootloader is unverified] → A
  timeout of minutes lets any upload finish first; one bench task checks an
  upload with the watchdog running.
- [The offset is too short for a worst case not yet seen] → An overrun still
  sends, keeps the phase, and is logged; the per-cycle duration in the log
  shows the margin shrinking before it runs out.
- [A built unit predates the rail switch or the divider] → It still runs: the
  SHT45 stays powered and idle is ~180 µA higher, or the pack voltage is left
  out of its packets.
- [`_spec/`'s receiver-budget tables assume ~4 ms of air time; a v1 outdoor
  packet is 25 bytes on air, ~5.2 ms] → No conclusion moves; the receiver
  change revisits `arrival-tracking.md` and §18 with the real figure.
- [Deleting `experiments-tx` drops its LED blinks and per-cycle flash check] →
  The serial log carries the same information; git keeps the code.

## Migration Plan

1. Build `tx` and the host tests beside `experiments-tx`, which keeps
   building unchanged: `tx/` starts from copies of its SHT45 and pack
   drivers, and the radio driver keeps `cc1101SendRandomPacket()` for it. The
   duplication lasts only until step 3.
2. On the bench, flash one unit with `tx` and compare its log and idle current
   with the experiments' figures.
3. Delete `firmware/experiments-tx/`, `[env:experiments-tx]` and
   `cc1101SendRandomPacket()`; set `default_envs = tx`. Notes in the deleted
   files that `_spec/` does not already hold are promoted there first, and
   references to them are repointed.

Rollback is a revert; the experiments firmware is in git.

## Open Questions

- The final `OFFSET`, from the first bench logs. It changes no requirement.
