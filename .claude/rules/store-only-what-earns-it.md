# Store only what earns its place

**Core rule:** Before writing information into a lasting artifact — a document, a knowledge
entry, a note, a summary — rate it on three independent dimensions and store it only when
all three justify it. Whatever fails a test is not lost: record a reference to where it
lives and reconstruct it on demand.

This applies wherever information is captured for later: project state, planning documents,
knowledge bases, handover notes, README prose, ingest artifacts. It is the counterpart of
@.claude/rules/single-source-of-truth.md, which governs *values that must stay equal*; this
rule governs *information that could simply be looked up*.

Most stored information is a **cache** of something else — a file, a config, an external
system — and it inherits every cache problem: it goes stale, nothing reports a miss, and a
wrong entry reads exactly like a right one. Deciding what to store is deciding what to cache
rather than re-fetch, and the three dimensions below are how that call is made.

## The three dimensions

- **Value** — will anyone make a different decision because this was written down? Not "is it
  true", not "is it interesting" — is it *load-bearing* for a future choice.
- **Reconstruction cost** — how expensive is it to re-derive from its authoritative home right
  now? Reading a file, running a command, and following a call chain are all cheap. Asking the
  user to restate a decision they already made is expensive.
- **Volatility** — how likely is it to be wrong soon? Judge it as a lifetime: static, a year,
  a month, a week. Where the source is a person rather than a file, this is their confidence
  in what they told you.

Rate all three, every time. They are independent, and a strong score on one earns nothing on
another — expensive to reconstruct does not make something valuable, and valuable does not
make it durable.

## The filter

Store it only if it passes all three. Failing any single test is enough to leave it out.

- **Low value → don't store.** Volume is a cost of its own: it buries what matters and it all
  has to be read.
- **Cheap to reconstruct → don't store.** Store the pointer, not the content. A pointer to a
  file survives every edit to that file; a description of the file does not.
- **Likely to expire soon → don't store.** A copy that outlives its accuracy is worse than no
  copy, because it reads as authoritative and carries no warning.

## Judging volatility

Volatility is the subjective one. When the source is a file or a system, two ways to pin it
down, in order:

1. **Name the event that would make this wrong** — a file changing, a decision being
   superseded, a deploy happening. If you can name it, that is the expiry trigger and it tells
   you the lifetime. If you genuinely cannot name one, the information is static: it describes
   something that already happened and cannot un-happen.
2. **Estimate from the source's own rate of change** — how often has that file, config, or
   external system actually moved.

**When the source is a person.** A decision or a requirement has no file to re-read, so it is
expensive to reconstruct and usually worth storing — but that does not make it static, and
treating it as settled when it is not is the trap. Its lifetime is the person's confidence in
it. Prefer to infer that from how they said it: a choice made among options they weighed
differs from a quick answer given to unblock you, and something already revised once may move
again. Where the answer is load-bearing and the conversation does not settle it, ask directly.

## Record the ratings

The three dimensions decide *whether* to store. What you then write down beside the entry is
only the part the artifact does not already carry.

Where the artifact has a format of its own, that format governs and the ratings do not compete
with it. An entry in `services_agents/_spec/project-knowledge.md` is plain prose with no front-matter or fields of
its own: it states its source — who said or decided it, and when — names its cross-links to other
ids in prose, and ends with its expiry trigger.

The source already says how well established a claim is: a choice the user made among weighed
options reads differently from an assumption nobody confirmed. What it does not say is what would
make the entry *wrong*. That is the gap worth filling: where the stored text is a snapshot of
something that can still move, end the entry with an `Expires …` sentence that names the event.

```markdown
## DEC-009 — The card is written to the Data Lake implsvcdatalake

The user chose "Move to implsvcdatalake" over keeping preprodimplsvcfoundry on 2026-08-28,
settling the storage conflict ISS-002 records.

Expires when the user revisits the storage target, or a later change commits to a different one.
```

A decision made by a person rates high on the first two dimensions — it changes later choices,
and re-fetching it means asking them again — and stays provisional on the third however settled
it feels today. `static` is the exception, reserved for a record of something that already
happened and cannot un-happen. Left unwritten, the expiry trigger has to be re-derived by every
reader, and none of them can tell a permanent record from a snapshot of last week's config.

## Worked example: lessons and observed experiments — usually store

A lesson or an experiment records what was observed in the past, not what is true now, so
**volatility does not apply** — it cannot expire. That leaves two tests.

Reconstruction cost usually passes easily: re-running the experiment is expensive, and often
impossible once the conditions are gone. It filters out only the trivial case — a check
anyone can repeat in seconds, which should be repeated rather than recorded.

Value is the test that actually does the work here, and it is the one to think hardest about.
"The deploy failed and we fixed it" changes no future decision. "Deploys fail when the role
grant lands after the identity is created, so the grant has to follow `azd deploy`" changes
the next deploy script anyone writes. Record the second; drop the first.

## Worked example: how the code works — never store

An explanation of how code works fails two tests at once: it is one file read away (cheap),
and it is wrong the moment anyone edits that file (volatile). It gets written anyway, because
it is easy to produce and looks like diligence.

```text
# ❌ BAD — cheap to reconstruct, and stale on the next commit
"The storage port defines four async methods: put, get, list, delete."
 — it defines five; `exists` is missing from the list, and nothing reported the miss.

# ✅ GOOD — a pointer that survives every edit, plus the part no file states
"The storage contract is agent1_intake_harvester/store/port.py — read it before adding a
 backend. Where the card is written was contested across two spec sections and the running
 configuration: ISS-002 records the conflict, DEC-009 settles it."
```

What survives the cut is the part the code cannot state: what was rejected, what must not be
done, and what is absent.

## Why this rule exists

Keeping stored information correct is work, and it is work that never finishes: every copy has
to be re-checked against whatever it was copied from, on no schedule and with nothing to signal
that one has fallen behind. That cost scales with how much has been written down, so the only
reliable way to reduce it is to write down less.

That is what the three dimensions buy. Anything cheap to re-derive costs nothing to leave out,
because reconstructing it on demand always gives the current answer, while a stored copy of it
needs maintaining forever. Cheap to reconstruct and quick to expire is the combination that
should never be written down.
