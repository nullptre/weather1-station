# Git is the history — except for lessons, which must stay

The working tree states what is true **now**. Git records what was true
before. Never make the current version carry both.

But some knowledge must not fall into git history, because we need it in
front of us all the time. Before deleting anything, sort it:

- **Archaeology** — what a file *used to say*, and the story of how it
  changed. Delete it. `git log -p` has it.
- **A durable lesson** — something we learned that is still true and is
  not re-derivable from the current code and documentation. Do not
  delete it. Promote it to the knowledge base (below) and link to it.

Deleting a lesson to satisfy the delete rule is the one failure mode
this rule most wants to prevent.

## Delete what stopped being true

When changing code, documentation, comments, or config, remove
superseded content outright. Do not leave it next to a note explaining
that it changed:

- No `Corrected:` or "an earlier revision said…" callouts.
- No "previously specified", "originally argued", "this used to be X".
- No commented-out code kept just in case.
- No deprecated function, branch, or config key kept with a
  "no longer used" comment.
- No changelog prose narrated inside a document that isn't a changelog.

Keep the *substance* a change taught, rewritten as a plain present-tense
statement. Explain why the current design is right, not why the old one
was wrong: "the cache key includes the tenant id because …" — never "an
earlier version wrongly omitted the tenant id."

## Durable knowledge belongs in one findable place

Collect lessons in a single location rather than scattering them through
whichever files happen to touch them. Use whatever the project already
has — a `lessons-learned/`, `notes/`, `docs/gotchas/`, or equivalent
directory. If none exists and a lesson needs recording, create one at a
predictable top-level path and point at it from the README or CLAUDE.md,
so the next person and the next agent can find it without being told.

Treat that location as **current knowledge, not an archive**: present
tense, kept true, and pruned when a lesson genuinely stops applying.

Record a lesson when it is:

- An assumption that turned out wrong and cost real time.
- A third-party gotcha — library, API, service, tool, vendor — that its
  own documentation does not warn you about.
- A constraint whose violation is expensive, destructive, or hard to undo.
- A test or measurement that contradicted the documented behaviour, with
  the actual numbers or output.
- The reasoning behind a decision that looks arbitrary from outside.
- A failure that has now happened more than once.

Leave it out when it is re-derivable by reading the current code, or
when it is only the story of a document's own revisions.

**Link it from where it bites** — the section, module, or function whose
reader needs it — so it is reachable without already knowing it exists.
Reference by path and heading, and keep the pointer to one line. When the
collection grows past a few files, add an index so the set can be scanned
at once.

When a correction would erase a lesson, move it there first, then make
the deletion.

## Sweep for the debris a change leaves behind

An edit strands things outside the paragraph you touched. Before calling
the change done, check:

- **Headings** describing the old state — e.g. one still reading
  "current approach is inadequate" after it was replaced with a good one.
- **Status lists and TODOs** holding items already resolved.
- **Summaries, overview tables, and inventories** repeating the old value.
- **Cross-references** pointing at a section that no longer says that.

Grep for the old value and for retrospective phrasing across the whole
repo, not just the file you edited.

## If the past genuinely needs mentioning

Occasionally the reader needs it — a migration gotcha, behaviour that
will bite anyone who knew the old version. Keep it to one short clause,
inline, phrased so it does not compete for attention. A parenthetical,
never a callout block.

## Also not archaeology

- **Rejected-alternative rationale.** A "why not X" section stops a
  settled decision from being re-litigated; it is live reasoning.
- **Files whose job is history**: `CHANGELOG.md`, release notes, and
  migration guides. Also ADRs, where superseded entries are retained by
  design — do not prune them.
- **Comments explaining a non-obvious constraint** that still applies.
