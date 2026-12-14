# Verify with automated checks; plan a manual check only when it earns its place

**Core rule:** A change is verified by checks the agent runs itself: native tests, builds,
`static_assert`s, greps, rendered previews. A **manual check**, one that needs the user to
upload to a board, watch the panel or the LED, photograph, measure with a meter or paste
serial output, goes into a change only when no automated check can answer it **and** its
answer either decides work that depends on it or catches a failure that is serious and would
otherwise stay hidden. A check that will almost certainly pass, and whose failure would be
cheap to notice and fix later, is not worth the user's time.

This applies when designing a change (what design.md and tasks.md plan to verify), when
implementing it (what you ask the user to do before calling a task done), and when deciding
whether it can be archived. It does not govern diagnosing a failure the user has already
seen. There, asking them to run something is an ordinary check under
@.claude/rules/diagnose-by-elimination.md.

## What earns a manual check

First, **no automated check can answer it.** The behaviour lives in the hardware (current
draw, the radio link, timing on the real clock, what the panel controller does with a
command), not in logic the `native` environment could run. Then at least one of:

- **Its result decides later work.** A measurement or experiment whose figure sizes a window,
  confirms a power budget, or chooses between designs. Schedule it before the work that rests
  on it, so a surprise changes the plan instead of forcing rework.
- **It guards against a serious failure that normal use would not reveal.** A watchdog that
  never fires, an idle current that drains the pack over weeks, an upload that cannot reach a
  running board, a unit that stops transmitting without a sign. Serious means a dead or
  unrecoverable unit, lost data, or a device that quietly stops doing its job.

## What does not

- **Confirming what the tests already pin.** If the scene tests assert a new indicator's text
  and `static_assert`s hold its position, uploading the build to see the indicator appear
  checks the same thing a second time.
- **A fault the user would see in normal use and could fix cheaply.** A misplaced label, a
  wrong LED colour, a column off by one: it shows the next time anyone looks at the device,
  and the fix is a small follow-up change. Finding it later costs little more than finding
  it now.
- **A question of how it looks.** That is settled at design time, from a preview rendered
  with the real fonts and the display code's arithmetic, not by a bench task after the code
  is written.

When a manual check seems necessary, first ask whether a small change would make it
automatable: logic moved out of hardware code into a function the `native` tests cover, as
the scene, the tracker and the packet codec already are, or an invariant held by a
`static_assert`. Do not build test machinery larger than the check it replaces
(@.claude/rules/no-speculative-complexity.md).

## Hard constraints

- **A task is done when its automated verification passes.** Do not stop mid-implementation
  to ask the user to upload and look, unless the task is a bench task that earned its place.
- **A bench task names what earns it.** Its first line says what its result decides or which
  serious failure it guards against. If you cannot name either, it does not belong in the
  change.
- **Do not pad a justified bench task.** Add only the observations that earn their place, not
  every visual check that could ride along. Each one is more for the user to do and report.
- **Accept the residual risk; do not chase it.** Passing tests and a clean build are enough to
  call a low-risk change done. Say it was verified by tests and builds, not that it was seen
  working on the device.
- **When you cannot tell whether a check clears the bar, ask** the user rather than planning
  it by default.

## How to apply

Before planning or requesting a manual check, ask: *"Can an automated check answer this? If
not, does its result decide later work, or catch a serious failure nothing else would
reveal?"* If both answers are no, leave the check out.

```text
# ❌ BAD — a bench task that confirms what the native tests already pin
5.1 Bench: upload `rx` and photograph the panel. Verify the new indicator shows beside
    the reading, and judge whether its text reads clearly.

# ✅ GOOD — no bench task. The scene test asserts the indicator's text, a static_assert
#          keeps it clear of the reading, and the change is done when `pio test -e native`
#          passes and `pio run -e rx` builds. A wrong offset would show on the panel the
#          next time anyone looks at it, and would be fixed in a follow-up change.
```

```text
# ✅ GOOD — a measurement whose figure decides the design
Bench (decides how far the listening window can shrink): paste 30 consecutive arrivals
of unit 0 and record the residuals and their spread in _spec/lessons-learned/.

# ✅ GOOD — guards against a failure normal use would not reveal until the unit is dead
Bench (a hung transmitter must recover): add a temporary hang and verify the watchdog
resets the unit within two intervals.
```

## Why this rule exists

Every change so far carried a bench section, and in the display changes most of its items
asked the user to upload a build and confirm by eye what the code was written to do: that a
reading, a row or a layout appears where the design put it. The user skipped one such check
and archived the change as working, with any issue found later going into a new change. The
bench work that did change outcomes was of another kind: the idle-current measurements that
decided which rails are switched, the arrival residuals that decide how far the listening
window can shrink, and the watchdog's behaviour through sleep and through an upload. Nothing
short of the real hardware could have shown those.
