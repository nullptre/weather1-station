# Prefer a single source of truth over hardcoded duplicates

When the same value must hold in more than one place, define it **once** in an authoritative
location and have every other place **reference or derive** it — never copy the literal into
each spot. Duplicated literals drift out of sync silently; a reference cannot.

This applies everywhere, not to any one file: config (`azure.yaml`, Terraform, CI/CD), shell
scripts, code constants, and docs.

## Hard constraints

- **One authority per value.** Pick the place that owns the value (a Terraform variable/output,
  an env var, a single constant/setting) and treat it as the source of truth.
- **Reference, don't copy.** Elsewhere, use a substitution / import / derivation that resolves to
  that authority (`${VAR}`, a variable read, an imported constant, a computed output) instead of
  re-typing the literal.
- **If you truly must duplicate, make drift loud.** When a reference genuinely isn't possible,
  add a comment at each copy pointing to the others, and prefer a fail-fast check over silent
  drift.
- **Don't over-abstract.** A value used in exactly one place needs no indirection. This rule is
  about values that are *shared* and must stay equal — not every literal.

## How to apply

Before writing a literal, ask: *"Does this same value already live somewhere else, or will it?"*
If yes, reference the existing authority instead of copying it.

```yaml
# ❌ BAD — container name hardcoded here AND in terraform.tfvars; the two drift independently
PROJECT_BLOB_CONTAINER: agent1-intake-harvester-outputs

# ✅ GOOD — resolved from the authority (Terraform output → azd env) so a rename flows through
PROJECT_BLOB_CONTAINER: ${PROJECT_BLOB_CONTAINER}
```

```python
# ❌ BAD — the same default repeated at every call site
timeout = int(os.environ.get("HTTP_TIMEOUT", "30"))

# ✅ GOOD — one constant, referenced everywhere
DEFAULT_HTTP_TIMEOUT = 30
timeout = int(os.environ.get("HTTP_TIMEOUT", DEFAULT_HTTP_TIMEOUT))
```

## Why this rule exists

Copied literals are correct only until one copy changes. `azure.yaml` once hardcoded a blob
container name that also lived in `terraform.tfvars`; renaming one would silently leave the agent
pointing at the wrong container. Wiring the value through a single authority (Terraform output →
azd env → `${PROJECT_BLOB_CONTAINER}`) made a rename impossible to get half-right.
