# Project Details

![Inside RV-1's cab](https://raw.githubusercontent.com/Lit4alrt7/ARES-VI/main/Documentation/media/rover-cab.jpg)

What ARES-VI is made of, how big it is, and how the parts talk to each other.

## At a glance

| | |
|---|---|
| Genre | First-person hard sci-fi survival horror |
| Engine | Unreal Engine 5.3, one C++ runtime module (`MarsSurvival`) |
| Code size | 183 C++ files, about 56,000 lines (v0.2.1) |
| Platform | Windows 10/11, 64-bit |
| Campaign | 12 Sols in four acts, 81 objectives, designed for about eight hours, then free roam |
| Download | 182 MB zip, about 0.3 GB unpacked (v0.2.1) |
| Look | PS1-era on purpose: vertex jitter, affine texture warp, Bayer dither, CRT scanlines |
| Audio | Synthesised in real time; A.R.I.A. speaks through the Windows speech API |

## Built in code

Almost nothing in the game is a hand-made asset. The station modules and their machines, the props, the rover, the terrain, the plants (leaf by leaf), the UI and every sound are generated in C++ at build or load time. The content folder holds a handful of materials, the `AresStation` map and two splash images. That's why the download is small, and why the whole game can be reviewed as code.

## The campaign

| | |
|---|---|
| Structure | Four acts: Isolation (Sols 1–3), Contamination (4–7), Collapse (8–11), Climax (12) |
| A Sol | Objectives on a card, a daily routine, rover runs from Sol 2, and a sleep step the bunk enforces |
| Escalation | Each act raises symptom intensity, the creature's pressure and how often storms hit |
| Choices | The RTG routing on Sol 9, taking the serum, A.R.I.A.'s humour setting. Together they shape a nine-page epilogue |
| After the end | Free roam: the station keeps running, A.R.I.A. rotates standing orders every 10 minutes, storms and the creature stay active |
| Next | The story update: the Caracas family storyline and the guilt-voiced creature. See the [roadmap](https://github.com/Lit4alrt7/ARES-VI/blob/main/Documentation/Project-Roadmap.md) |

Time runs at 60× (one real second is one station minute). Simulation rates in code are per game hour, converted through `MarsTime`.

## How the pieces fit

```
AMarsGameMode ─── splash, main menu, briefing, tutorial card, saves, task screens
   │
   ├─ UMarsNarrativeDirector ─ the 12-Sol objective list; completes steps from
   │                           Report("EventName") calls or world conditions
   ├─ UMarsDirector ────────── the base that learns where you settle and turns on it
   ├─ UMarsEnvironmentSubsystem ─ Sol clock, temperature, dust storms, solar events
   ├─ UMarsStationSubsystem ── module registry, RTG grid, alerts
   └─ UAriaSubsystem ───────── telemetry in, A.R.I.A.'s reports and conversation out

AMarsCharacter (you)
   ├─ UPlayerBiometricsComponent ─ dose, CO2, MetHb, bio-load, stage, panic
   ├─ UEVASuitComponent ────────── suit O2, scrubbing, battery heater
   ├─ UHallucinationDirectorComponent ─ threat → phantoms, encounters, flashes
   └─ URetroPostProcessComponent ─ physiology → the PS1 post-process

World: AMarsStationGenerator (two floors, ring, shaft), AMarsTerrainGenerator,
       AMarsSurfaceGenerator (sites, beacons, logs, wrecks), AMarsTrackedRover,
       AMarsBaseModule ×N (pressure, heat, seals, CO2, hull), stations, hatches
```

Three patterns hold it together:

- **Telemetry, not omniscience.** Modules and the body expose plain-text telemetry. That's all A.R.I.A. ever sees, and hallucination intensity is deliberately left out, so the station computer really can't see what you see.
- **Events over polling.** Modules broadcast punctures, breaches and pressure alarms; the body broadcasts stage changes, phantoms and flashes. UI, audio, A.R.I.A. and the story subscribe.
- **One interaction contract.** Every machine implements `IMarsInteractable` (tap or hold **E**). Hands-on jobs open a task screen through the game mode and only apply their result on success.

## Systems by folder

| Folder | Files | What's in it |
|---|---|---|
| `World/` | 50 | Station, terrain and surface generators, environment, storms, ladders, roof, vents, doors, hull breaches, rover sites, wrecks, radiation, audio logs |
| `UI/` | 26 | HUD, menus, A.R.I.A.'s terminal, the CCTV monitor, the six task screens, the arcade game, the epilogue |
| `Core/` | 23 | Game mode, narrative director, the base director, lore, hints, saves, settings, tutorial |
| `Stations/` | 14 | Every interactive machine, the CCTV bank, packaging unit, upper-deck stations |
| `Base/` | 11 | Pressurised modules: pressure, heat, seals, CO2, hull |
| `Equipment/` | 10 | Pistol, physical bullets, weld gun, torque wrench, dosimeter |
| `Player/` | 12 | The character, biometrics, suit, fatigue, claustrophobia, first-person arms |
| `Audio/` | 8 | Procedural synth, mixer, A.R.I.A.'s voice and speech shaping |
| `Items/` | 7 | Item types, inventory, pickups |
| `AI/` | 6 | A.R.I.A.: telemetry, the offline dialogue core, the optional online client |
| `Hallucination/` | 6 | The threat model, the creature and its manifestations |
| `Props/` | 4 | The procedural prop and plant builders |
| `Vehicles/` | 2 | RV-1 |
| `Rendering/` | 2 | The retro post-process driver |

Class-level detail: [Architecture.md](https://github.com/Lit4alrt7/ARES-VI/blob/main/Documentation/Architecture.md).

## From source to download

| Step | Tool |
|---|---|
| Build | Visual Studio 2022 (MSVC 14.44.35207, pinned) or the editor's rebuild prompt |
| Package | `Scripts/Package-Windows.ps1`: Shipping build, cook, stage, zip, `VERSION.txt`, SHA-256 |
| Torrent | `Scripts/New-Torrent.ps1`: a web-seeded `.torrent` and magnet link for the zip |
| Publish | `Scripts/Publish-Release.ps1`: the GitHub Release with the zip, checksum, torrent, magnet link and the teaser |
| Media | `Scripts/Capture-Media.ps1`: screenshots, GIFs and smooth 24 fps clips straight from the game, unattended |
| Teaser | `Scripts/Build-Trailer.ps1`: the README gameplay GIF, the teaser thumbnail and the teaser video |
| Wiki | `Scripts/Publish-Wiki.ps1`: mirrors `Documentation/wiki/` to this wiki |

Release builds are packaged from a clean checkout of a pushed commit, so what you download matches the source tagged on the release.

---

← [Gameplay & Systems](02-Gameplay-and-Systems.md) · Next: **[Download & Controls →](04-Download-and-Controls.md)**
