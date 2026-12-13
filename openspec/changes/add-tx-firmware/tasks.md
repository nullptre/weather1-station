# Tasks

Bench tasks are run by the user: they flash the board and paste the serial
output or meter reading back. Nothing here uploads to a board on its own.

## 1. Build environments

- [x] 1.1 Move the board settings out of `platformio.ini`'s common `[env]` into a named section that every board environment `extends`; verify `pio run -e experiments-tx` and `pio run -e experiments-rx` still build.
- [x] 1.2 Add `[env:native]` (`platform = native`, Unity, `test_build_src = yes`, a `build_src_filter` admitting only the pure and cycle modules) with one smoke test; verify `pio test -e native` runs it and passes.

## 2. Packet codec

- [x] 2.1 Write `firmware/shared/packet.{h,cpp}` — header, values, mask order, encode, decode, reset-reason codes — including only `<stdint.h>`/`<stddef.h>`; verify `test/test_packet` covers every `radio-packet` scenario (including the exact 8-byte header for packet 258, the reject cases and all eight mask combinations) and passes under `pio test -e native`.

## 3. Conversions

- [x] 3.1 Write `firmware/tx/convert.{h,cpp}`: SHT45 words to 0.01 °C and unclamped 0.01 %RH, ADC counts to pack millivolts, `RESETREAS` to the reset-reason code with pin, watchdog, software, lockup precedence; verify `test/test_convert` passes, including the SHT45 endpoints (0 → −4500 and −600; 65535 → 13000 and 11900) and a register with several reason bits set.

## 4. Transmitter boot

- [x] 4.1 Add `cc1101Send(payload, len)` returning a result and printing nothing, and give `cc1101Begin()` an output-power parameter defaulting to 0 dBm; make `cc1101.h` free of `Arduino.h`; keep `cc1101SendRandomPacket()` for `experiments-tx`; replace the TX-path comment that says production should sleep on GDO0 with a pointer to `_spec/hardware-architecture.md` §19 "The Cycle in Firmware"; verify both experiments environments still build.
- [x] 4.2 Create `firmware/tx/` from copies of `experiments-tx`'s `sht45` and `pack`, reshaped to return values without printing per cycle and with `Arduino.h`-free headers; add `unit_config.h` (unit ID 0, 300 s, 0 dBm); write `main.cpp`'s boot sequence per design.md "Boot", with a compile-time check that `convert`'s `RESETREAS` masks match the nRF headers; verify `pio run -e tx` builds.
- [x] 4.3 Bench: flash `tx` and paste the boot log; verify it reports the radio, the flash in deep power-down, the SHT45 (or its absence), the pack voltage and the reset reason, and that boot does not wait 5 s for a serial port when USB power is absent.

## 5. Schedule and cycle

- [x] 5.1 Write `firmware/tx/schedule.{h,cpp}` per design.md (deadlines and the transmit wait via `vTaskDelayUntil` from a reference, overrun by signed tick difference, watchdog configured and fed) and `test/fakes/fake_schedule.cpp` as a clock; verify `pio run -e tx` builds and a clock test in `test/test_cycle` passes.
- [x] 5.2 Write `firmware/tx/cycle.{h,cpp}` returning a report, wire it into `main.cpp`'s `loop()` with the report printed after the transmission, and add `fake_cc1101`, `fake_sht45`, `fake_pack`; verify `test/test_cycle` covers every `tx-cycle` scenario that has no hardware in it — deadlines across slow work and the tick wrap, transmission at D(n) + OFFSET, the overrun, the first packet, sensor absent and failing, radio absent, pack voltage below 1000 mV, the sequence through a failed send, the watchdog fed after every send, unit ID 0 — and passes, and that `pio run -e tx` builds.

## 6. Bench verification

- [x] 6.1 Bench: with USB attached, paste at least three consecutive cycle logs; verify packets one interval apart, the measurement duration well inside OFFSET, a successful transmit outcome, sequence numbers 0, 1, 2 …, and readings that match the room.
- [x] 6.2 Bench: on the pack with USB disconnected, measure the current drawn from the pack between cycles; verify that, less the regulator's own quiescent current, it is within the ~5 µA idle budget of `_spec/hardware-architecture.md` §16.4, and record the figure as a measurement log in `_spec/lessons-learned/` with its conditions.
- [x] 6.3 Bench: with a temporary, uncommitted hang added after a few cycles, verify the transmitter resets within two intervals and its next boot log and packets report reset reason 2 (watchdog).
- [x] 6.4 Bench: upload a new build while `tx` is running with its watchdog started; verify the upload completes, and replace "whether it keeps running into the bootloader is unverified" in `_spec/hardware-architecture.md` §19 with what was observed.
- [x] 6.5 Set OFFSET from the measurement durations in the 6.1 logs, keeping at least twice the longest observed; remove the matching Open Question from design.md; verify `pio test -e native` still passes.
- [ ] 6.6 Set `CYCLE_INTERVAL_S` in `firmware/shared/interval.h` back from the bench's 30 s to the 300 s the `tx-cycle` spec requires, and drop "30 s while the boards are tested on the bench" from its comment; verify `pio run -e tx` builds and `pio test -e native` passes.

## 7. Retire experiments-tx

- [ ] 7.1 Promote into `_spec/` any note in `firmware/experiments-tx/` that `_spec/` does not already hold, and repoint the references to its files (`_spec/lessons-learned/time-is-counted-in-ticks.md` on the SHT45 retry and on the sleep note, `firmware/shared/telemetry.cpp` on `pack.cpp`); keep the provenance lines that say where a past measurement came from; verify `grep -rn experiments-tx _spec firmware` returns only those provenance lines.
- [ ] 7.2 Delete `firmware/experiments-tx/`, `[env:experiments-tx]` and `cc1101SendRandomPacket()`, set `default_envs = tx`, and update the `platformio.ini` comments that mention `experiments-tx`; verify `pio run -e tx`, `pio run -e experiments-rx` and `pio test -e native` all pass.

## Workflow follow-up

- Archive the change once the bench tasks are done, so `tx-cycle` and `radio-packet` land in `openspec/specs/`.
- Unit identity, and every item the proposal lists as out of scope, is a later change.
