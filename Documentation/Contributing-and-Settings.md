# Contributing & Repository Settings

Part 1 is how changes get into `main`. Part 2 is how the repository itself is configured, and why. Code conventions are in [CONTRIBUTING.md](../CONTRIBUTING.md).

---

## Part 1: Pull requests

### Branches

| Branch | For |
|---|---|
| `main` | Always builds. Every release is tagged from it |
| `feature/<short-name>` | New systems or content |
| `fix/<short-name>` | Bug fixes |
| `docs/<short-name>` | README, wiki pages, `Documentation/` |
| `release/<version>` | Only if a release needs fixes while `main` moves on |

### Workflow

1. **Issue first** for anything bigger than a small fix, so the approach can be agreed before work starts. Use the forms: bug report, playtest feedback, idea or balance.
2. **Branch** from an up-to-date `main`.
3. **One change per pull request.** A rover fix and a README rewrite are two pull requests.
4. **Open the pull request.** The template asks for what changed, why, how it was tested, and a checklist. Fill it in; reviewers rely on it.
5. **Review.** Expect questions about save compatibility, game-time units, and whether a story step depends on something in the map.
6. **Merge** with **squash and merge**: one commit per pull request on `main`, titled with the pull request's summary.
7. The head branch is deleted automatically after the merge.

### What gets a pull request sent back

- It doesn't build, or it adds warnings in project code.
- It changes `AresStation.umap` or other binary assets without prior agreement (binary files can't be merged; one person's work would be lost).
- It contains an API key, a token or a personal path.
- Behaviour or controls change and the docs don't.
- It mixes unrelated changes.

### Commit messages

A short summary line in the imperative ("Fix vent hatch jam on reload"), a blank line, then details if they help. Reference issues with `Fixes #123`.

---

## Part 2: Repository settings

Recommended configuration, with what's already applied marked **✓**.

### About (repository home page, ⚙ next to "About")

| Field | Value |
|---|---|
| Description ✓ | One line: what the game is, the engine, the hackathon origin |
| Website ✓ | The latest release (`/releases/latest`), or the Pages site if it's kept |
| Topics ✓ | `unreal-engine`, `unreal-engine-5`, `cpp`, `game`, `survival-horror`, `mars`, `sci-fi`, `procedural-generation`, `indie-game`, `windows` |
| Releases, Packages, Deployments | Show Releases; hide Packages (none are published) |

### General → Features

| Feature | Setting |
|---|---|
| Issues | On. Forms in `.github/ISSUE_TEMPLATE/` |
| Wiki | On, with **Restrict editing to collaborators only**. The pages are mirrored from `Documentation/wiki/` by `Scripts/Publish-Wiki.ps1`, so edit them in the repository, not on the web |
| Projects | On. See the board layout in the [Project roadmap](Project-Roadmap.md#project-board) |
| Discussions | Optional. Useful once playtesters want to talk outside bug reports |
| Sponsorships | Off unless set up |

### General → Pull Requests

- **Allow squash merging** ✓ (default message: pull request title and description). Turn off merge commits and rebase merging to keep `main` linear.
- **Always suggest updating pull request branches**: on.
- **Automatically delete head branches** ✓.

### Rules → Rulesets

**`main` branch ruleset**

| Rule | Why |
|---|---|
| Restrict deletions | `main` can't be deleted by accident |
| Block force pushes | The history stays as published. Turn this on once the current history is final |
| Require a pull request before merging | Once there is more than one contributor. A solo maintainer can leave it off and push directly |
| Require linear history | Matches squash merging |

**Tag ruleset for `v*`**: restrict updates and deletions, so a published release tag can't be moved to a different commit.

### Releases

- Release names: `ARES-IV vX.Y.Z: <headline>`. Tags: `vX.Y.Z`.
- Publish as a **full release** (not a pre-release), or the README's `/releases/latest/download/` button breaks.
- Every release carries the zip, `SHA256SUMS.txt`, the build table (version, commit, UTC time, SHA-256) and known issues. Process: [Releasing.md](Releasing.md).

### Pages

GitHub Pages is currently enabled from `main` and renders the README as a site. Keep it if you want a public landing page at `lit4alrt7.github.io/ARES-VI`; otherwise turn it off under **Settings → Pages**, because each push to `main` triggers a Pages deployment.

### Security

Covered in [Quality-and-Security.md](Quality-and-Security.md#6-repository-security-settings): security policy ✓, private vulnerability reporting ✓, secret scanning ✓.

### Access hygiene

- **Collaborators** (Settings → Collaborators): only people actively working on the game. Review the list before each release.
- **Deploy keys and webhooks**: none needed. Remove any you don't recognise.
- **Your account**: two-factor authentication on; review **Settings → Applications** (authorised OAuth apps and GitHub Apps) and personal access tokens now and then, and revoke what you no longer use.
- **Git LFS**: check **Settings → Billing → Git LFS** occasionally. Each saved version of the map adds about 236 MB.

### Labels and milestones ✓

| Labels | |
|---|---|
| Triage | `bug`, `playtest`, `idea`, `balance`, `performance` |
| Area | `station`, `rover`, `creature`, `wrecks`, `story`, `aria`, `documentation` |
| Process | `release` |

Milestones follow the roadmap: **v0.2.1** (wreck sites in the map), **v0.3.0** (story update), **v1.0.0** (full release). Details in the [Project roadmap](Project-Roadmap.md).

### `.gitignore` in one paragraph

Unreal's generated folders (`Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/`, `Build/`), IDE files, compiled artefacts, packaged builds and archives, `Release/` (packaging output), Python bytecode, logs and temp files, and `.env` files. Binary game assets aren't ignored; they go through Git LFS.
