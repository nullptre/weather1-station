# Do not add complexity for edge cases you have not confirmed exist

Default to the simplest solution that works. Add complexity — extra branches, options,
abstractions, defensive handling, or a heavier design — only when there is a **confirmed
need** or the **risk of skipping the case is critical**. The failure this prevents is
assuming a hypothetical edge case exists, handling it, and complicating the solution for a
situation that never actually arises.

This applies to code, documentation, and troubleshooting alike. Padding documentation with
caveats for situations that do not occur, or chasing a hypothetical cause before confirming
the real symptom, is the same mistake as coding for an input the caller never produces.

## The decision procedure

When a possible edge case would push you toward a more complex solution, work down this
ladder before adding the complexity:

1. **Verify whether the case actually exists.** Read the code, follow the call chain, run
   the tool — establish whether the input, state, or situation can really occur. This is the
   same verification discipline as @.claude/rules/verify-before-verdict.md, applied to a
   design decision instead of a verdict.
2. **If you cannot verify it yourself, ask the user** whether the case occurs, rather than
   assuming it does.
3. **If the user does not know, estimate the harm of not handling it.** How bad is it if the
   case exists and you skipped it?
4. **Default to the simplest solution.** Choose the more complex option only if the need is
   confirmed (steps 1–2) or the harm is critical (step 3).

## Hard constraints

- **An unconfirmed edge case is not a reason to add complexity.** Do not add handling,
  branches, options, or abstractions for a situation you have not confirmed can occur.
- **Simplicity never overrides being current and adequately secure.** Compare options by
  simplicity only among those that are not deprecated or outdated and whose security risk
  stays within what the current project's security requirements accept — these are part of
  what "works", not optional complexity. The acceptable bar is context-dependent: a
  low-severity issue may be tolerable while a higher-severity one rules the option out.
  Choosing the current, adequately secure approach over a simpler but deprecated or
  over-risky one is therefore never speculative complexity.
- **Verify currency and the security bar; do not assume either.** Both are load-bearing
  facts (see @.claude/rules/verify-before-verdict.md), so establish them before committing to
  a candidate. When you are not certain an approach is current, confirm it against an
  authoritative, up-to-date source — package metadata, official docs, or a docs/web search —
  rather than relying on memory, whose knowledge has a cutoff. Read the acceptable security
  bar from where the project states its security requirements; if none is stated and the
  choice is load-bearing, ask rather than guessing the threshold.
- **When two solutions both work, pick the simpler one** unless a confirmed need or a
  critical risk requires the more complex one.
- **"Critical" means severe harm, not merely possible harm** — data loss, a security hole,
  corruption, or user-facing breakage. A low-harm case defaults to the simple solution even
  when you could not fully verify it; note the assumption you made.

## How to apply

Before adding complexity for a case, ask: *"Have I confirmed this case exists? If not, can I
verify or ask? If no one knows, is the harm of skipping it critical?"* Add the complexity
only when the answer is a confirmed need or a critical risk.

```text
# ❌ BAD — adds null checks and config branches for inputs the caller never produces,
#         without ever checking what the caller actually passes.
# ✅ GOOD — verifies the caller's real inputs and handles only those.

# ❌ BAD — picks a queue-and-worker design "in case volume grows," for a load one function
#         handles today, with no confirmed volume.
# ✅ GOOD — uses the single function now, and notes it can be revisited if real scale appears.

# ❌ BAD — a troubleshooting note lists five hypothetical causes, none confirmed to occur.
# ✅ GOOD — documents the cause actually observed and says how to check for the others.
```

## Why this rule exists

Complexity added for a case that does not exist is pure cost: more code to read, test, and
maintain, and a common path that is now harder to see — with no benefit in return. Whether
the case exists is usually cheap to check, and checking it decides the matter. Verify first;
add complexity only when the need is real or the risk is critical.
