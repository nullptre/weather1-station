# Proposal

## Why

Two outdoor transmitters are built, and the only firmware they can run is
`experiments-tx`: a bench demo that blinks LEDs, sends random bytes, and sleeps
for a fixed time *after* its work, so its period drifts with whatever the work
cost. The receiver's design depends on transmitters that free-run on an exact
period, transmit at a predictable instant and carry real measurements
(`_spec/arrival-tracking.md`), and nothing yet does that.

## What Changes

- New production transmitter firmware in `firmware/tx/`, built by the existing
  `[env:tx]`: wake on absolute tick deadlines, measure, transmit at a fixed
  offset after the deadline, feed a watchdog that runs through sleep, and
  otherwise stay in the low-power state the experiments established.
- A packet format, v1, and its encoder/decoder in `firmware/shared/`, so the
  receiver can decode it later with the same code.
- The CC1101 driver sends a caller's payload (`cc1101Send`) instead of random
  bytes, and takes its output power from the caller.
- The SHT45 and pack-voltage drivers move from `experiments-tx` into
  `firmware/tx/` and return values instead of printing them.
- Host unit tests in a native PlatformIO environment: the codec and the unit
  conversions directly, and the transmitter's cycle against hand-written fakes
  linked in place of the drivers.
- `firmware/experiments-tx/` and its `[env:experiments-tx]` are deleted once
  `tx` does everything they did. **BREAKING** for anyone building that
  environment; git keeps it.
- Unit identity stays unresolved (`_spec/hardware-architecture.md` §20). Every
  unit sends unit ID 0, runs on 300 s and transmits at 0 dBm, from one
  constant that settling identity replaces.

Out of scope, each for a later discussion: decoding on the receiver, a USB
command interface or calibration, GDO2 and listen-before-talk, and a BMP390
driver.

## Capabilities

### New Capabilities

- `tx-cycle`: what a transmitter does from boot onward — its schedule, its
  transmit instant, what it measures and when it skips, the watchdog, logging,
  and the low-power state it returns to between cycles.
- `radio-packet`: the over-the-air packet both ends agree on — its layout,
  units, versioning, and how it grows when a unit gains a sensor.

### Modified Capabilities

(none — `openspec/specs/` is empty)

## Impact

- Code: new `firmware/tx/`; `firmware/shared/cc1101.{h,cpp}` (send API, output
  power), new `firmware/shared/packet.{h,cpp}`; headers of modules the cycle
  calls stop including `Arduino.h`; `firmware/experiments-tx/` removed.
- Build: `platformio.ini` gains a native test environment; the board
  environments stop sharing a top-level `[env]` the native one would inherit.
- New dev dependency: PlatformIO's native platform and Unity, host side only.
- Hardware: none. A built unit without the rail switch or the divider still
  runs; it idles higher, or leaves the pack voltage out of its packets.
- Reasoning written into `_spec/` with this change:
  `_spec/arrival-tracking.md` *Sizing the Window*;
  `_spec/hardware-architecture.md` §19 *The Cycle in Firmware*, §20 *Why the
  Packet Has This Shape*, §21; `_spec/lessons-learned/time-is-counted-in-ticks.md`
  *The tick count wraps every 48.5 days*.
