# Trace specs and code to the reasoning docs

**Core rule:** The reasoning behind the design lives in `_spec/` — the reasoning docs and
`_spec/lessons-learned/`. OpenSpec specs (`openspec/specs/`) and code comments say *what*,
and point to `_spec/` for *why*. They do not restate the reasoning, and they never point
anywhere else for it.

This is the traceability side of @.claude/rules/single-source-of-truth.md: each piece of
reasoning has one home, and everything that depends on it points there. Pointers use the
format @.claude/rules/git-is-the-history.md sets — path and heading, one line.

## Hard constraints

- **Specs link their reasoning.** A spec's Purpose names the `_spec/` docs it rests on. A
  requirement whose reason is not self-evident carries a line starting `Reasoning:` after its
  SHALL statement, pointing to the section that gives the reason.
- **Code links where it embodies a design decision.** When code is the way it is because of
  something decided in `_spec/` — an interval, an ordering, a pin, a part that must be put to
  sleep — its comment points to that section. A comment may still explain the local
  mechanism (why this register, why this call order); the system-level why gets a pointer,
  not a paraphrase.
- **Link targets are `_spec/` only, never `openspec/changes/`.** A change directory moves when
  the change is archived, and its `design.md` becomes history, so a pointer into it either
  breaks or points at history.
- **Reasoning a change produces goes into `_spec/` within that change.** If a decision in a
  change's `design.md` will still be true after the change is archived, write it into the
  relevant `_spec/` doc as part of the change, and have `design.md` link to it. `design.md`
  keeps only what concerns the change itself: sequencing, rollout, risks of the transition.
- **No pointer without a target.** If the reasoning is not yet written anywhere in `_spec/`,
  write it there first. Never link to a section that does not say it.

## How to apply

Before writing a requirement or a comment that rests on a design decision, ask: *"Where in
`_spec/` is the reason for this written, and will that place still say it after this change
is archived?"*

```text
# ❌ BAD — points into the change, which moves on archive and then is only history
Reasoning: openspec/changes/add-tx-firmware/design.md, "Decision 2"

# ✅ GOOD — the reasoning was written into _spec/ during the change; the spec points there
Reasoning: `_spec/arrival-tracking.md` — "Sizing the Window"
```

```cpp
// ❌ BAD — re-argues the system design inline, where it drifts from the doc
// The receiver sizes its window from our jitter, and every ms of window costs it
// 0.053 uA, so we wait for a fixed offset after the wake tick... (eight more lines)

// ✅ GOOD — the local consequence in a line, the why by pointer
// Transmit at a fixed offset from the wake tick, not when the reading finishes:
// _spec/arrival-tracking.md, "Sizing the Window".
```

## Why this rule exists

OpenSpec archives a change's `design.md` together with the change, so a reason recorded only
there disappears from view once the change is done — while the requirement and the code it
justified stay in front of everyone. The transmitter's fixed delay between waking and
transmitting is the kind of decision that looks arbitrary from the code alone; it stays
defensible only if its reason lives in `_spec/` and both the spec and the code lead there.
