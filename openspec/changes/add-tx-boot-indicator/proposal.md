# Proposal

## Why

When a transmitter is powered, by fitting or changing its pack or by an upload on the
bench, nothing on the unit shows whether it booted or whether the pack is any good. The
only way to know is a serial monitor or the receiver. That is also the one time someone is
standing at the unit looking at it, so the XIAO's own RGB LED can answer both questions
then, at no running cost.

## What Changes

- At the end of every boot, the transmitter flashes its LED green once (300 ms), pauses
  (500 ms), then flashes blue once (300 ms) if the pack reads at least 3.2 V, or red six
  times (150 ms each) if it reads below. A reading below 3.2 V includes no reading at
  all, such as USB with no pack connected or a board with no divider: blue means the pack
  was checked and is good.
- The pack reading that decides blue or red is taken just before the verdict flash. By
  then the green flash and the pause have given the divider's filter time to settle on a
  freshly connected pack, so the reading is within a few percent of the pack's voltage.
- The boot log gains one line giving that reading and the verdict.
- The LED stays dark from then on, exactly as now. The existing requirement that keeps
  it dark "in normal operation" now says "once its boot indication has ended".
- `_spec/` drops "There is no LED: outdoors nobody looks at it" and states why the LED
  speaks once, at boot, and why the verdict reading is taken late in boot.

Out of scope: reporting a missing radio or sensor on the LED (boot completes without
them today and green still means only that boot reached its end), any LED use between
cycles, and a low-battery decision at the receiver.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `tx-cycle`: a new requirement specifies the boot indication, and "The log follows the
  transmission" keeps the LED dark once that indication has ended instead of "in normal
  operation".

## Impact

- `firmware/tx/main.cpp`: the boot indication, run at the end of `setup()` after every part
  is brought up and before the boot summary, the watchdog and the schedule start.
- `firmware/tx/pack.h`: the 3.2 V low-pack threshold, beside `PACK_ABSENT_BELOW_MV`.
- `_spec/hardware-architecture.md` §19, "The Cycle in Firmware"; `_spec/transmitter-wiring.md`,
  "Pack Voltage Sense" and "What Is Deliberately Not Connected".
- Boot takes about 1.1 s longer with a good pack and about 2.5 s longer with a low one. The
  first packet still goes out one offset after boot ends, so the cycle period and the
  transmit instant are unaffected. The extra lit time once per boot is negligible against
  the budget in `_spec/hardware-architecture.md` §16.4.
- No host-test changes: the indication is GPIO timing, checked on the bench.
