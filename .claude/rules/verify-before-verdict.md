---
name: verify-before-verdict
description: Always verify the load-bearing facts an assumption rests on BEFORE stating any verdict, risk, or conclusion. Applies to every review, assessment, recommendation, or claim.
---

# Verify assumptions first, then conclude

**Core rule:** Do not present an inference as a fact, a risk, or a verdict until you have
verified the load-bearing facts it rests on. If a claim would change your recommendation,
verify it with the code/tools *before* you state it — not after someone challenges it.

This rule is always on. It applies to code reviews, spec assessments, architecture
opinions, bug diagnoses, "critical issues" lists, and any sentence that asserts something
is true, risky, missing, broken, or safe.

## Separate what you KNOW from what you INFER

Before writing a verdict, sort each supporting claim into one of two buckets:

- **Known** — you have directly observed it (read the code, ran the tool, saw the output).
- **Inferred** — you are extrapolating from a prior, a convention, a partial signal, or
  "this is how such systems usually work."

An inference is fine as a hypothesis. It is **not** fine to state it as a fact or a live
risk. If an inference is load-bearing for the verdict, it must be promoted to *Known* by
verification, or explicitly labelled as an unverified assumption.

## Decide what is load-bearing, and verify that first

A fact is **load-bearing** if the verdict changes when the fact flips. Those are the ones
to verify first — cheapest, highest-leverage checks before you write a single conclusion.

Ask: "If this assumption is wrong, does my verdict collapse?" If yes → verify now.

Cheap-to-verify facts must never be shipped as risks. "X might not be present / might not
run / might be missing" is a `grep`/`Read`/tool call away from being answered — answer it
before you raise it. Presenting an easily-checkable unknown as a hazard is the exact
failure this rule exists to prevent.

## The order of operations

1. Draft the verdict and list the facts it depends on.
2. Mark each fact **Known** or **Inferred**.
3. For every **Inferred** fact that is load-bearing: verify it (Read the file, run the
   tool, follow the call chain end to end) — do this *before* publishing the verdict.
4. Only then state the verdict. Anything still unverified must be flagged in plain words
   as an assumption, with the check needed to close it.

## Verify along the whole chain, not just the definition

Finding that something is *defined* is not proof that it *runs*, *applies*, or *is in
effect*. Follow the chain to the point that actually matters:

- Defined ≠ executed (is the code path reached?).
- Written to a file ≠ applied to the live system (does startup/CI/deploy run it?).
- Present in one branch/env ≠ present in the one under discussion.
- Called ≠ its result is used.

Trace from the claim to the runtime reality that backs it before you rely on it.

## Phrasing discipline

- State as fact only what you verified. Use "I verified X by …" not "X is probably …".
- For anything unverified, say so explicitly and name the one check that would resolve it.
- Prefer under-claiming to over-claiming. A hedged, checkable statement beats a confident
  wrong one.

## Why this rule exists

A verdict was once delivered that a required DB constraint "may not be present in the live
database," framed as a critical risk — based only on having seen the constraint defined in
a migration file. A few minutes of verification (startup runs pending migrations before
serving, the engine applies unapplied migrations even on a fresh DB, and a continuous
migration re-applies the constraint idempotently every boot) showed the constraint is
reliably present. The "risk" was a cheap-to-check unknown that should have been resolved
*before* it was ever raised. Verify first; conclude second.
