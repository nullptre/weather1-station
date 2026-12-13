# Diagnose by elimination: use checks that can rule something out

**Core rule:** When more than one explanation could produce the symptom in front of you, use only
checks whose possible outcomes would **eliminate** at least one explanation — and raise your
confidence only when an outcome actually eliminated one. A check that every live hypothesis predicts
the same way is not evidence, however cheap or authoritative-looking its result is.

This is the diagnostic counterpart of @.claude/rules/verify-before-verdict.md. That rule governs the
facts a verdict rests on: verify them before stating it. This one governs how you pick the checks in
the first place, and what a result entitles you to conclude. It applies wherever the question is
"why is this happening?" — a failing test, a slow endpoint, a pipeline that breaks intermittently, a
configuration change with no effect, a document that contradicts the code, a number that does not
match its source.

Throughout, a **check** is any action that produces new information: reading code or data, inspecting
a record, reproducing a case, running something, or asking the person who would know.

## The procedure

1. **List the candidate explanations before choosing a check.** Two is usually too few, and the one
   that bites is usually the one never listed. Always include the dull ones: the thing does not
   exist yet, the step never ran, the change was never deployed, you are looking at a different
   environment, an earlier failure in the same run left the system half-built.
2. **Predict the outcomes before you make the check.** For each result it could produce, say which
   candidates that result would rule out. If no result rules anything out, the check is not
   diagnostic — do not spend a decision on it.
3. **Watch for an overdetermined symptom.** If two candidate causes are both present right now, the
   failure implicates neither, since either alone would produce it. Remove or fix one, then observe
   again. Until then that symptom carries no information.
4. **Do the cheapest *discriminating* check first** — not the cheapest check. A cheap check with no
   discriminating power costs more than it looks, because you pay for it with a false update.
5. **Update only on discriminating outcomes.** Repeating a non-discriminating check, or adding a
   second one, does not accumulate into confidence.

## Keep the record outside your head

An investigation that runs past a few steps outlives what you can reliably hold in context, and the
candidate you lose is usually the one you named first. Keep a written record — a scratch file, a task
list, whatever this session gives you — and update it after every check, instead of carrying the
state in your head or scattered across earlier messages.

```text
SYMPTOM      the exact observation, quoted rather than paraphrased
CANDIDATES   numbered; each marked open / eliminated / confirmed, and for any that is not open,
             the result that changed it
CHECKS DONE  what you predicted each would eliminate, what it actually showed, and what it
             actually eliminated — often nothing, which is the case most worth writing down
PENDING      checks you have named but not yet made, especially cheap ones you set aside
```

The last line is what pays for the habit: a discriminating check named early and then forgotten is a
common way to spend a long investigation going the wrong way. Never move a candidate out of `open`
without naming the result that moved it.

## Hard constraints

- **No check without a prediction.** If you cannot state in advance what a given result would
  eliminate, do not present its result as support for a conclusion.
- **Never let a check that narrows the *fix* pose as one that confirms the *cause*.** Learning that a
  remedy is unavailable says nothing about which explanation is true. Keep the two claims apart.
- **Certainty may rise only on discriminating evidence.** Do not let wording drift from "likely" to
  "confirmed" to "definitively" while the evidence stays flat. If your language strengthened, name
  the result that earned it.
- **Do not close a diagnosis by eliminating your own shortlist.** "Not A, therefore B" holds only if
  A and B are exhaustive, and a shortlist you wrote yourself rarely is.
- **Exhaust the cheap discriminating checks before proposing expensive or outward-facing work.**
  Escalating to another person or team, opening a ticket, or starting a large rewrite on an
  unconfirmed cause spends other people's effort on your hypothesis.
- **Judge a diagnosis by its method, not its outcome.** A conclusion that turned out right does not
  make the reasoning sound; being right by luck predicts being wrong next time. Audit the checks you
  chose, not the answer you landed on.

## Examples

```text
# ❌ BAD — two candidate causes are live at once, so the failure implicates neither
Symptom:    the integration test fails with "connection refused".
Candidates: (a) the test database was never started, (b) the connection string is wrong.
Check run:  restart the test runner and run it again. It fails the same way.
Concluded:  "confirmed — the connection string is wrong."
The flaw:   if the database is not running, the test fails whatever the connection string says.
            A second identical failure was guaranteed before it was run, so it eliminates nothing.

# ✅ GOOD — remove one candidate first, so the next observation has exactly one meaning
Start the database and confirm it accepts connections. Now re-run the test. A failure at this
point can no longer be explained by (a), so it genuinely points at the connection string.
```

```text
# ❌ BAD — a result that narrowed the FIX, read as though it confirmed the CAUSE
Symptom:    an endpoint became slow after a release.
Candidates: (a) a new N+1 query, (b) a cold cache, (c) a slower upstream dependency.
Check run:  "can we raise the cache TTL?" — no, this data has to be fresh, so that fix is out.
Concluded:  "so it must be the N+1 query."
The flaw:   finding that one remedy is unavailable says nothing about which cause is operating.
            Candidates (b) and (c) are exactly as alive as they were before the check.

# ✅ GOOD — record only what it settled, then pick a check that can rule something out
"Raising the TTL is not an option, but all three causes are still open. Count the queries per
 request and time the upstream call — each of those results eliminates one candidate."
```

## Why this rule exists

This rule was written after a diagnosis that reached the correct conclusion by a method that could
not have known it was correct: two checks were treated as decisive when neither could separate the
explanations in play, and the one cheap check that would have separated them was named early and
never run. Arriving at the right answer that way is the failure this rule guards against — nothing
in a correct outcome signals that the reasoning was unsound, so the method survives to fail next
time.
