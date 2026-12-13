Project-local install

```
cd /Users/yn/dev/yn/weather1
npm install --save-dev --save-exact @fission-ai/openspec@2.4.1
echo "node_modules/" >> .gitignore
npx openspec init --scope project
```

- What it creates: package.json, package-lock.json and node_modules/ in the repo. Commit the first two; the lockfile pins the exact dependency tree.
- How you run it: as npx openspec …. npx finds the copy in node_modules/.bin first.

The wrinkle: the skills openspec generates tell Claude to run a bare openspec … command, and with a local install that command isn't on the PATH. Claude would hit "command not found" and usually fall back to npx openspec, but that's friction. A one-line note in this repo's CLAUDE.md fixes it: "openspec is installed locally; run it as npx openspec". A side effect is that npx openspec … doesn't match the skills' pre-approved Bash(openspec:*) rule, so Claude would ask you before each openspec command. Given the openspec feedback concern, that's arguably a plus.

How much stays local either way

- Install location doesn't decide this. The skills and the openspec/ folder stay in this repo only because of init --scope project, whichever way you install.
- Per-user files are written either way: ~/.config/openspec/config.json (settings and an anonymous ID) and ~/.local/share/openspec/projects.json (a local list of project paths, never sent anywhere).
- The global binary does nothing unless you call it. So "global binary + --scope project" already keeps openspec out of your other projects. What the local install adds is a version pinned per project and no change to your machine-wide PATH.

My recommendation

Go local, since that's your stated goal. The lockfile also lets you verify the install. I can run those four steps, compare the new lockfile against the dependency tree the reviewers audited (to confirm nothing drifted in the last hour), and add the CLAUDE.md line. The one change in this firmware repo you might not want is a package.json at its root; say the word and I'll set it up.
