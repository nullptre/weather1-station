# Make changes proportionate, and review them in context

When you add or change something — code, documentation, or config — match the size,
prominence, and emphasis of the change to its actual importance, and review the change in
the full context of the file before you finish. The failure this prevents is judging an
edit in isolation, where it reads fine on its own, while in the whole file it is out of
proportion or repeats something that already exists.

## Hard constraints

- **Prefer the smallest, least prominent form that does the job.** A minor point gets minor
  treatment: no new top-level section for a caveat, no emphasis on every phrase, no large
  block of text or code for a small need.
- **Emphasis is a budget.** Bold, headings, and top placement all signal importance, so
  spend them only on what is actually important. When everything is emphasized, nothing is.
- **Match the surrounding style and density.** New text or code should read as if it
  belongs — the same tone, the same level of detail, and the same formatting conventions as
  what is already there.
- **Review the finished change in the whole file, as a reader will.** Before you stop, read
  the whole artifact (or the whole surrounding span) and confirm the change fits: it does not
  dominate what was already there, it does not clash in style, and it does not duplicate
  content that already lives elsewhere — the prose and code side of
  @.claude/rules/single-source-of-truth.md. If the point already has a home, state it there
  once rather than adding a second copy.

## How to apply

Before finishing an edit, ask: *"Read as part of the whole file, is this change's weight
proportional to its importance, and does it belong here without repeating something that is
already stated elsewhere?"*

```text
# ❌ BAD — a minor scope caveat added as its own top-level section, two paragraphs, bold on
#         every phrase, so it reads as the file's headline; and the same clarification is
#         also written into another section.

# ✅ GOOD — the caveat is one short paragraph with no emphasis, placed as a small note, and
#          stated in exactly one place.
```

```text
# ❌ BAD — a five-line explanatory comment and a new helper for a one-line need used once.

# ✅ GOOD — a one-line change that matches the surrounding code, with no new abstraction.
```

## Why this rule exists

A two-line scope clarification was once added to a rule file as its own bold, top-level
section spanning two paragraphs, and the same clarification was written in two places at
once. Each edit looked clear on its own; read in the context of the whole file, the caveat
outweighed the conventions it was qualifying and the clarification was duplicated. Sizing the
change to its importance, and reading the finished file as a reader before stopping, would
have caught both.
