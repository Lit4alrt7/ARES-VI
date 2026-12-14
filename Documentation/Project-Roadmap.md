# Project Roadmap

Where ARES-VI is, what comes next, and what has to be true before each release goes out.

**Current release:** [v0.2.1](https://github.com/Lit4alrt7/ARES-VI/releases/tag/v0.2.1), wreck sites in the map, the game-feel pass and the first teaser (11 December 2026). What changed: [CHANGELOG.md](../CHANGELOG.md).

## Phases

| # | Phase | Scope | Status | Milestone |
|---|---|---|---|---|
| 1 | Foundation | Procedural station and props, habitat simulation (pressure, heat, seals, CO2, hull), body and disease model, A.R.I.A., the creature and phantom damage, PS1 look, procedural audio | ✅ Done | — |
| 2 | Campaign | 12 Sols in four acts, sleep gating, RTG choice, nine-page epilogue, free roam | ✅ Done | v0.2.0 |
| 3 | Base and rover | Floor 2 (Observation Deck, A.R.I.A. Core, Upper Bio-Dome, Crew Lounge), roof access, duct M-1 with two-sided vent hatches, RV-1 tracked rover, physical cargo and crating, CCTV monitor, six task screens, one-time hints | ✅ Done | v0.2.0 |
| 4 | Wreck expeditions | KESTREL, MERIDIAN and the optional TETHYS; radiation dose and shielding; the creature in the wrecks | ✅ Done | v0.2.1 |
| 4b | Game feel | Surface footsteps, suit weight and landings, interaction feedback, clean screen exits, layered ambience, base escalation, claustrophobia, keepsakes, mission log | ✅ Done | v0.2.1 |
| 5 | Story update | The Caracas engineer and his family, the relays failing on Sol 2, the daughter's drawing and the wife's message, the guilt-voiced creature, bunk scenes, flashback cutscenes | 🔵 In development | **v0.3.0** |
| 6 | Showcase | Teaser, smooth gameplay clips, wreck screenshots (done in v0.2.1); full trailer and the published wiki | 🟡 Partly done | **v0.3.0** |
| 7 | Playtest and polish | Full-campaign runs, pacing pass, performance pass, intro music, portable launcher scripts | ⚪ Planned | **v1.0.0** |

## Milestones

### v0.2.1: wreck sites in the map ✅

- [x] Regenerate `AresStation.umap` with the surface generator (`Content/Python/setup_mars_project.py`) so the KESTREL, MERIDIAN and TETHYS sites and beacons exist, and save it
- [x] Check the map contains the three wrecks and their objectives (cipher core, waveguide + cryo-pump, medical cache)
- [x] Sol 6 by automated story test: arrive at the KESTREL (step completes), take the cipher core, leave the hull, "OUT OF KESTREL" checkpoint
- [ ] Play Sol 6 by hand through the maintenance trunk, and Sol 10 (MERIDIAN) and the optional TETHYS end to end *(carried to playtesting)*
- [x] Capture wreck stills and clips (`wreck-kestrel`, `clip-wreck` in `Scripts/Capture-Media.ps1`)
- [x] Package, smoke-test, publish v0.2.1; remove the Sol 6 known issue from the README, wiki and release notes

### v0.3.0: story update

- [ ] New protagonist: an American engineer dispatched from Caracas; personnel file, briefing and A.R.I.A.'s knowledge updated (`Core/MarsLore.cpp`)
- [ ] The daughter's illness and the contract that pays for her transplant, introduced in the briefing and the crew quarters
- [ ] Quantum relays fail on Sol 2; Earth mail stops
- [ ] The daughter's drawing and the wife's last message as things he can find and return to in the station (the v0.2.1 keepsake system, with new contents)
- [ ] A.R.I.A.'s lines rewritten for the new story: warm, supportive, his guiding light
- [ ] The creature speaks ("You left them there." "You won't make it." "It wasn't worth it." "There is no forgiveness for you."), escalating by act, through the existing whisper system
- [ ] Night scenes in the bunk (crew quarters)
- [ ] Flashback cutscenes of the family and the choice to leave
- [ ] Continuity: the Sol 10 Directorate file (it calls Miller a man with "no dependants"), the personnel file and the "Portland" epilogue page rewritten for a man with a family
- [ ] Epilogue rewritten for the new ending
- [ ] Full trailer cut from the new scenes and linked in the README's trailer slot (the v0.2.1 teaser holds the slot until then)
- [ ] Wiki published to the Wiki tab (`Scripts/Publish-Wiki.ps1`)

### v1.0.0: full release

- [ ] At least three complete campaign playthroughs, start to epilogue, with notes
- [ ] Pacing pass against the eight-hour target
- [ ] Performance pass: storms, CCTV, the wrecks
- [ ] Custom intro music (`Content/Audio/IntroTheme.wav`)
- [ ] Portable `Open_`/`Play_` launcher scripts (no hard-coded paths)
- [ ] Decide on the optional comm-window timer (`AMarsGameMode::CommWindowMinutes`)
- [ ] Code signing, if possible, so SmartScreen stops warning

## Release readiness checklist

Every release goes through this list. Details: [Releasing.md](Releasing.md) and [Quality-and-Security.md](Quality-and-Security.md#4-safe-release-packaging).

- [ ] `main` builds: Development Editor and Shipping, 0 errors, no new warnings in project code
- [ ] Every actor a story step needs is present in the saved map
- [ ] Packaged from a clean worktree of the pushed commit
- [ ] Packaged exe launched and run for at least a minute; no crash folder
- [ ] A new mission played to the furthest Sol the release claims
- [ ] Release notes: download link, what's new, known issues, build table with SHA-256
- [ ] Published as a full release; the README download button downloads the zip and the checksum matches
- [ ] README, wiki and roadmap updated to match the build

## Project board

GitHub Projects isn't set up yet. To track the milestones on a board: **Projects → New project → Board**, link it to this repository, then:

| Column | Holds |
|---|---|
| Backlog | Ideas and accepted issues without a milestone |
| Next | Issues in the current milestone, not started |
| In progress | Being worked on |
| Testing | Merged, waiting for an in-game check |
| Done | Verified in a build |

Add two fields: **Milestone** (v0.2.1, v0.3.0, v1.0.0) and **Area** (station, rover, creature, wrecks, story, A.R.I.A., docs). Turn on the built-in workflows that move closed issues to Done.
