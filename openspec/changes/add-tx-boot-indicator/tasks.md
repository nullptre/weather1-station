# Tasks

Bench tasks are run by the user: they flash or reset the board and paste the serial
output back, or report what the LED did. Nothing here uploads to a board on its own.

## 1. Reasoning in `_spec/`

- [x] 1.1 In `_spec/hardware-architecture.md` §19, "The Cycle in Firmware", drop "There is no LED: outdoors nobody looks at it." from the "Nothing is printed before the packet is out" bullet, and add a bullet saying the LED speaks once, at the end of boot. Cover: why then (powering a unit, by fitting or changing its pack or by an upload, is the only time someone is looking at it); what it shows; why blue only for a pack that was read and is good; 3.2 V as the user's chosen threshold (2026-12-13), with the unit running on down to the regulator's 1.8 V minimum input (§16.2), so red asks for fresh cells; the cost once per boot against §16.4. Verify `grep -rn "There is no LED" _spec` returns nothing and the new bullet matches its neighbours in length and style.
- [x] 1.2 In `_spec/transmitter-wiring.md`, "Pack Voltage Sense", add the filter's lag: about 0.24 s time constant, so a freshly connected pack reads correctly only after about a second, and a decision taken at boot reads the pack as late in boot as it can. In "What Is Deliberately Not Connected", add a parenthetical that the XIAO's own LED gives the one boot indication (`hardware-architecture.md` §19). Verify both headings named in the spec delta's `Reasoning:` lines exist and now say what the lines point to.

## 2. Firmware

- [x] 2.1 Add `PACK_LOW_BELOW_MV = 3200` to `firmware/tx/pack.h` beside `PACK_ABSENT_BELOW_MV`, with a short comment pointing to `_spec/hardware-architecture.md` §19, "The Cycle in Firmware". Verify `pio run -e tx` builds.
- [x] 2.2 In `firmware/tx/main.cpp`, add the boot indication per design.md. It is a static function with no `CFG_DEBUG` guard, switching channels with `digitalWrite()`, and takes a fresh `packReadMillivolts()` after the green flash and pause. It prints one log line with that reading and the verdict before flashing the verdict. Call it at the end of `setup()`, after `cycleBegin()` and before the summary `printf`, `watchdogStart()` and `scheduleStart()`. Reword the "The LED stays dark" comment to say it is dark until the boot indication. Verify `pio run -e tx` builds and `pio test -e native` still passes.

## 3. Bench verification

- [ ] 3.1 Bench, USB attached, pack connected: upload `tx` and paste the boot log and two cycles. Verify the LED shows green, a pause, then blue. Verify the indication line's reading agrees with the `Boot telemetry: pack` line and packet 0's pack voltage to within a few tens of mV. Verify packet 0 is logged after the indication and the LED stays dark through the cycles.
- [ ] 3.2 Bench, USB attached, no pack connected: reset and paste the boot log. Verify the indication line reads below 1000 mV and the LED shows green, then six red flashes.
- [ ] 3.3 Bench, USB disconnected: connect the pack to the unpowered unit and report what the LED does. Verify green then blue: a freshly connected pack is not misread as low.
- [ ] 3.4 Bench, USB attached, a bench supply in place of the pack: reset at 3.10 V and again at 3.30 V and paste both indication lines. Verify six red flashes at 3.10 V and blue at 3.30 V.

## Workflow follow-up

- Archive the change once the bench tasks pass, so the `tx-cycle` delta lands in `openspec/specs/`.
