<p align="center">
  <img src="Documentation/media/banner.jpg" alt="ARES-VI: the RV-1 rover docked at the Ares-IV outpost on Mars" width="100%">
</p>

<p align="center">
  <b>A hard sci-fi survival horror game set on Mars in 2087.</b><br>
  Alone at the Ares-IV outpost, you keep a failing station alive, drive a tracked rover across Arabia Terra,<br>
  and try to tell real footsteps from the ones your poisoned brain invents.
</p>

<p align="center">
  <a href="https://github.com/Lit4alrt7/ARES-VI/releases/latest/download/ARES-IV-Win64.zip"><img src="https://img.shields.io/badge/Download-Windows%2064--bit-c1440e?style=for-the-badge&logo=windows" alt="Download for Windows"></a>
  <a href="https://github.com/Lit4alrt7/ARES-VI/releases/latest"><img src="https://img.shields.io/github/v/release/Lit4alrt7/ARES-VI?style=for-the-badge&label=version&color=444" alt="Latest release"></a>
  <a href="https://github.com/Lit4alrt7/ARES-VI/releases"><img src="https://img.shields.io/github/downloads/Lit4alrt7/ARES-VI/total?style=for-the-badge&color=444" alt="Downloads"></a>
</p>

<p align="center">
  <a href="#download--play"><b>Download</b></a> &nbsp;·&nbsp;
  <a href="#first-5-minutes-on-mars">First 5 minutes</a> &nbsp;·&nbsp;
  <a href="Documentation/wiki/Home.md">Wiki</a> &nbsp;·&nbsp;
  <a href="#screenshots">Screenshots</a> &nbsp;·&nbsp;
  <a href="Documentation/Project-Roadmap.md">Roadmap</a> &nbsp;·&nbsp;
  <a href="https://github.com/Lit4alrt7/ARES-VI/issues/new/choose">Report a bug</a>
</p>

<p align="center">Created by <a href="https://github.com/Lit4alrt7"><b>Lit4alrt7</b></a> · Unreal Engine 5.3 · C++</p>

---

> **A.R.I.A. &nbsp;[ UPLINK ]**
> Uplink dark - but I am logging a repeating black-box ping on 401.5 MHz. Source: orbital relay R-3. R-3 was reported de-orbited on Sol 97. I will keep listening. The rest of the day is yours.

Twelve Sols. One crew member. A station computer that only knows what its sensors can measure, and something that keeps turning up where the sensors say nothing is.

![Gameplay montage: the RV-1 rover, the KESTREL crash site, the station, hands-on tasks, the CCTV monitor and the thing in the dark](Documentation/media/gameplay-demo.gif)

---

## Contents

- [Download & Play](#download--play)
- [First 5 minutes on Mars](#first-5-minutes-on-mars)
- [Gameplay in motion](#gameplay-in-motion)
- [Wiki](#wiki)
- [Known issues & feedback](#known-issues--feedback)
- [The game](#the-game)
- [The station](#the-station)
- [Features](#features)
- [Story](#story)
- [Controls](#controls)
- [Screenshots](#screenshots)
- [Building from source](#building-from-source)
- [Roadmap](#roadmap)
- [Project structure](#project-structure)
- [Documentation](#documentation)

---

## Download & Play

### ⬇ [Download ARES-IV-Win64.zip](https://github.com/Lit4alrt7/ARES-VI/releases/latest/download/ARES-IV-Win64.zip)

That link always points to the newest version. Every version, with its release notes and checksum, is on the **[Releases page](https://github.com/Lit4alrt7/ARES-VI/releases)**.

1. **Download** the zip above (Windows 10/11, 64-bit). You don't need Unreal Engine.
2. **Extract it.** Right-click the zip, choose **Extract All…**, and pick a normal folder such as `Documents\Games`. Don't run the game from inside the zip.
3. **Play.** Open the `ARES-IV` folder and double-click **`ARES-IV.exe`**.

If Windows SmartScreen says "Windows protected your PC", click **More info → Run anyway**. The demo isn't code-signed. Missing-DLL errors, checksums, updating and uninstalling are covered in **[INSTALL.md](INSTALL.md)**.

| Requirement | |
|---|---|
| OS | Windows 10 or 11, 64-bit |
| GPU | DirectX 11 or 12 |
| Memory | 8 GB RAM |
| Disk | About 1 GB free |
| Input | Keyboard and mouse |

**Other ways to get it.** GitHub Releases is the official source.

| Method | How |
|---|---|
| Direct link | The button above, or `https://github.com/Lit4alrt7/ARES-VI/releases/latest/download/ARES-IV-Win64.zip` (works with `curl -LO`, download managers and browsers) |
| Torrent / magnet | Every release from v0.2.1 has `ARES-IV-Win64.torrent` and `MAGNET.txt` attached. The torrent is web-seeded from GitHub, so it downloads even when nobody is seeding |
| Mirrors | Listed in the release notes if and when they're published |

Whichever way you get it, compare the zip's SHA-256 with the one in the release notes ([how](INSTALL.md#check-the-download-optional)). How the torrent and mirrors are made: [Distribution.md](Documentation/Distribution.md).

---

## First 5 minutes on Mars

A quick start so you don't get lost. Everything can be rebound under **Settings & Controls**.

1. **Start.** Main menu → **BEGIN NEW MISSION**. After the archival briefing you're standing suited in the **SEC-01 Airlock**, watching the supply shuttle leave.
2. **Do the suit training card** (top left). Walk through the inner hatch (**W**) and stow the suit at the EVA Prep rack (**E**). Hold the dosimeter (**4**). Scan yourself in the Med-Bay, print methylene blue at the bioprinter (**hold E**), inject it (**hold H**). Torque a cold seal (**3**, hold the left mouse button).
3. **Follow the light.** Floor chevrons and the on-screen marker always point to the current objective (**N** toggles them). **M** opens the tactical map. **T** opens A.R.I.A.'s terminal: ask "what should I do next?".
4. **Stay alive.** Drink (**5**) and eat (**6**). Take your medication (**H**: tap to choose, hold to inject). Use an O2 canister (**Q**) when air runs low. Sleep in the SEC-07 bunk once the day's work is done.
5. **The rover loop (from Sol 2).** Suit on, then **E** at RV-1 to board. **W/S/A/D** drive, **V** switches to the cab, **hold R** within about 25 m of a site to drill or deploy. Back home, **E** at the rear hatch lifts the core out. Seal it into a crate at the packaging unit (SEC-01, **hold E**) and carry it to the Xeno Lab.
6. **Radiation and hallucinations.** Storms and EVAs raise your dose; potassium iodide and shelter help. Skip meds, sleep or oxygen and *something* comes for you. You can shoot it, but the bullet keeps going and holes the hull. Weld the breach shut with the weld gun (**2**) before the pressure drops.
7. **Saving.** The game checkpoints every 4 minutes while you're inside a pressurised module. You can save by hand at any **MISSION LOG** terminal. Load with **CONTINUE** or from the pause menu (**Esc**).

---

## Gameplay in motion

### Teaser

<p align="center">
  <a href="https://github.com/Lit4alrt7/ARES-VI/releases/latest/download/ARES-VI-Teaser.mp4"><img src="Documentation/media/trailer-thumbnail.jpg" alt="ARES-VI teaser: click to watch" width="80%"></a><br>
  <b><a href="https://github.com/Lit4alrt7/ARES-VI/releases/latest/download/ARES-VI-Teaser.mp4">▶ Watch the teaser</a></b> (37 s, MP4, 16 MB). In-engine footage from the current build, attached to the <a href="https://github.com/Lit4alrt7/ARES-VI/releases/latest">latest release</a>.
</p>

### Clips

| | |
|---|---|
| ![RV-1 driving across the dunes](Documentation/media/rover-drive.gif) | ![The rover's drill rig at the crater site](Documentation/media/rover-drill.gif) |
| *RV-1 "Mule" on the move: skid-steered tracks, dust, live dashboard* | *The drill rig cutting a core at the crater* |
| ![The watering task in the Bio-Dome](Documentation/media/minigame-watering.gif) | ![The fullscreen CCTV security monitor](Documentation/media/cctv-monitor.jpg) |
| *Hands-on tasks: keeping the hydroponics alive* | *The security monitor: six cameras, static on every switch* |
| ![Orbiting RV-1 on the vehicle bay pad](Documentation/media/rover-orbit.gif) | ![RV-1 docked beside the station's domes](Documentation/media/rover-bay.jpg) |
| *RV-1 on the vehicle bay, charging between runs* | *Docked at the outpost: the Bio-Dome and the ring behind it* |

### Full trailer

The full trailer, with scenes from the [story update](#in-development-the-next-story-update), is planned for v0.3.0. It will go here and on the release page.

<!-- Full trailer slot: replace the paragraph above with
[![ARES-VI trailer](Documentation/media/trailer-thumbnail.jpg)](https://www.youtube.com/watch?v=VIDEO_ID)
-->

New GIFs and screenshots are captured straight from the game with [`Scripts/Capture-Media.ps1`](Scripts/Capture-Media.ps1) (see [Developer tools](Documentation/Developer-Tools.md#capturing-screenshots-and-gifs)).

---

## Wiki

Five pages that go deeper than this README. They live in [`Documentation/wiki/`](Documentation/wiki/Home.md) and are mirrored to the repository's **Wiki** tab.

| Page | Read it for |
|---|---|
| [Lore & Story](Documentation/wiki/01-Lore-and-Story.md) | Who you are, why you stayed, and what the creature is |
| [Gameplay & Systems](Documentation/wiki/02-Gameplay-and-Systems.md) | The two-floor station, the vents, RV-1, the daily tasks, the cameras |
| [Project Details](Documentation/wiki/03-Project-Details.md) | Scope, campaign structure and how the code fits together |
| [Download & Controls](Documentation/wiki/04-Download-and-Controls.md) | Getting the build running, every key, saving |
| [FAQ & Troubleshooting](Documentation/wiki/05-FAQ-and-Troubleshooting.md) | Common questions, performance, fixes |

---

## Known issues & feedback

**Build notes**

- **v0.2.1: the wreck sites are in the map.** The Sol 6 blocker from v0.2.0 is gone: the KESTREL, MERIDIAN and TETHYS crash sites, their beacons and their objectives are placed, and the KESTREL chain (arrive, pull the cipher core, get out, checkpoint) passes the automated story test. The walk-through routes inside MERIDIAN and TETHYS still need human playtests.
- **Not code-signed.** Windows SmartScreen asks you to confirm the first launch.
- **Full campaign not yet playtested end to end.** Every system has been tested on its own, but pacing across all 12 Sols, the RTG choice and free roam still need full runs. Your notes help.
- **Old saves.** Saves from v0.2.0 load, but the station has new furniture (keepsakes in SEC-07 and the Med-Bay). For the cleanest run, start a new game.
- **No log files in release builds.** If the game crashes, attach the newest folder from `%LOCALAPPDATA%\MarsSurvival\Saved\Crashes\` to your report.

**Performance tips**

- **Settings → Display → Render quality** (0–3) is the biggest lever. **Shadow quality** has its own row now: drop it to LOW or MEDIUM first if you want to keep the rest sharp. Resolution, V-Sync and a frame limit are there too.
- **CCTV:** the wall monitors only render while you're within about 25 m of the camera bank, and the fullscreen monitor redraws at about 15 fps. Walking away from the bank frees that GPU time.
- **Dust storms and solar storms** thicken the fog and volumetrics. If frames drop only in storms, lower Render quality by one step.
- The station is built procedurally while the level loads, so the first load takes longer than later ones. If you see stutter, close browsers and other heavy programs.

**Report a bug or share impressions:** [open an issue](https://github.com/Lit4alrt7/ARES-VI/issues/new/choose) and pick **Bug report** or **Playtest feedback**. Include the version from `VERSION.txt` in the game folder.

---

## The game

You are the last crew member at the **Ares-IV** forward outpost on Mars. The supply shuttle has left, the relay to Earth is unreliable, and the only voice in the station is **A.R.I.A.**, the station computer: warm, dry-humoured and loyal, and limited to what its sensors can measure.

**Something is in the station with you. Or is it?** Perchlorate poisoning, carbon dioxide build-up, cosmic radiation and a neuro-active organism from the brine under Arabia Terra slowly push you into hallucinations. You hear footsteps and knocking on the hull, catch a figure peeking around a hatch, see something crawling out of a ceiling vent or standing on a CCTV feed that A.R.I.A. swears is empty. Neglect your medication, sleep or oxygen and it *will* come for you. Shoot it and it comes apart in ash and static, but the round keeps going and punches a real hole in the pressure hull behind it.

The game is first-person, in Mars gravity (0.38 g). The whole world is built in code, from the station modules and props to the terrain, the plants and the audio. The look is deliberately PS1-era: vertex jitter, affine texture warping, Bayer dithering and CRT scanlines.

### Design pillars

1. **The body is the enemy.** Every threat is physiological or environmental: poison, CO2, radiation, cold, vacuum. The creature only hunts you when your body is failing.
2. **Doubt your senses.** Real station noises and hallucinated ones sound alike. The only reliable witness is a machine that can't see what you see.
3. **Every action has a physical cost.** A bullet fired at a phantom is still a hole in a pressure hull. Repairs, power and medicine compete for the same scarce resources.
4. **Grounded science.** Pressure, heat loss, seal embrittlement, methaemoglobin and radiation dose are modelled with plausible numbers, then tuned for play.
5. **Lo-fi on purpose.** A PS1-era look and procedural audio keep the focus on atmosphere and keep the download small.

---

## The station

Ares-IV is a two-floor habitat on a ring, with a rover pad outside and a roof you can climb onto.

**Floor 1: the ring**

| Module | What happens there |
|---|---|
| SEC-01 Airlock & Decon | EVA cycling, dust scrubbing, the packaging unit that crates rover cores |
| SEC-02 EVA Prep | Suit rack |
| SEC-03 Bio-Dome | Hydroponic racks, flower troughs, water dispenser, Chlorella harvester, maintenance duct M-1 |
| SEC-04 Xenobiology Lab | Analyzer glovebox, microscope, containment box |
| SEC-05 Med-Bay | Diagnostic scanner bed, bioprinter / medicine synthesizer, medical database, Mission Log terminal |
| SEC-06 Storage & Comm-Relay | Supply lockers, RTG core and power routing, comm-relay terminal, dish alignment, food locker, Mission Log terminal |
| SEC-07 Crew Quarters | Bunk, rest terminal, CCTV camera bank, exercise rig, rec console with mail from Earth |
| Ring corridor, junctions J-1 to J-4 | The loop between modules, watched by the station's cameras |

**Floor 2: the upper deck** (stairwell and fixed ladders)

| Room | What happens there |
|---|---|
| Observation Deck | A scanner behind the panoramic viewport: weather, the horizon (mark unexplored sites for the rover) and alerts |
| A.R.I.A. Core | Talk to A.R.I.A. face to face, or intercept signals on the deep-space band: Earth chatter, Directorate traffic, old Ares-III fragments |
| Upper Bio-Dome | The oxygen garden. Water it once a Sol for extra oxygen, less CO2 and less stress |
| Crew Lounge | The previous tenant's personal log terminal |

**Roof.** A hatch from the A.R.I.A. Core leads onto the roof catwalk (suit required). Storms can knock out the weather mast, which blinds the Observation Deck, and the relay panel, which deafens A.R.I.A.'s receiver, until you go up and fix them.

**Maintenance duct M-1.** A crawlspace between the Bio-Dome and Storage & Comm, sealed by vent hatches with push-buttons on both sides. Hatches jam, fans stall and grilles bend when shot, and something waits in the shaft.

---

## Features

- **12-Sol campaign in four acts** (about 8–12 hours) with a day/night cycle, dust storms, solar particle events, a choice about where the RTG's power goes, a nine-page epilogue shaped by your choices, and a **free-roam** mode afterwards.
- **Physically modelled habitat.** Each module simulates pressure loss through bullet holes, breaches and cold-cracked seals, heating against −80 °C nights, CO2 build-up and life-support repressurisation.
- **Four-stage disease system.** Methaemoglobin, radiation dose and an organism's bio-load push you from mild symptoms to systemic collapse with a lethal countdown. Check your stage at the Med-Bay scanner; the HUD won't tell you.
- **The creature and phantom damage.** It peeks around hatches, crawls out of vents, stalks you when you look away, stands in the road in front of the rover and appears on CCTV feeds. Its strikes spike your heart rate, tunnel your vision and drain stamina and health.
- **A station that won't stay safe.** The base learns where you settle and turns that comfort against you: a room you rely on sheds power and drops to amber emergency light, lamps stutter ahead of you, something knocks inside the wall or walks on the deck above, a hatch you use every day jams. Early on A.R.I.A. explains it. Later, she says it wasn't her.
- **Claustrophobia.** Ducts, wreck crawl trunks, the airlock and the rover cab are measured as you move through them. Tight spaces narrow your view and quicken your breathing; stand still for a moment to steady it.
- **Ballistic awakening.** Shooting it works, but every round that passes through leaves a whistling **hull breach** with a red strobe that bleeds pressure until you weld it shut.
- **RV-1 "Mule" tracked rover.** Treads that wrap around sprocket, road wheels and idler, skid steering, suspension bogies, a cab you can see yourself sitting in, a cockpit full of live gauges and screens, and a rail-mounted **drill rig** with a spinning bit and dust plume.
- **Physical cargo.** Lift cores out of the rover's rear hatch in both arms (no weapons while carrying), crate them at the packaging unit and haul them to the Xeno Lab. The assay yields the culture the bioprinter needs for the serum.
- **Six hands-on tasks.** Watering, treadmill running, medicine synthesis, glovebox unpacking, biometric scanning and wiring repairs, each its own short task screen.
- **Fullscreen CCTV.** A CRT security monitor with scanlines, static on every switch, timestamps and a clickable camera map (CAM-01 to CAM-06). When the infection is bad, something may stare back.
- **A.R.I.A.** Press **T** and type anything. A.R.I.A. answers on screen and aloud with a warm, natural Windows speech voice, knows your vitals, the station and the story so far, gives hints, tells real spaceflight history when you need courage, and has humour and honesty settings from 0 to 100 %. It runs entirely offline by default. An optional online conversation mode is described in [ARIA-Integration.md](Documentation/ARIA-Integration.md).
- **One-time contextual hints.** The first time something new happens (a breach, a jammed hatch, the shaft, the first strike), A.R.I.A. explains it once.
- **Game feel.** Footsteps change with what's underfoot: deck plate, regolith, the duct, stair grating, a wreck's hull. The camera bobs and sways with the weight of the suit, and a drop in 0.38 g lands with a dip, a nod and a two-boot thud. Switches click, levers clunk, and anything you can use gets amber focus brackets that snap tight when you press **E**.
- **Never stuck in a screen.** If a storm, a radiation spike or the creature arrives while you're at a terminal, a task or the CCTV, you're pulled back out cleanly, with your controls handed back. The same goes for the bunk, the rover and the pause menu.
- **Keepsakes.** A handwritten letter from his mother waits on the footlocker at the head of his bunk, his niece's crayon drawing is taped above it, and in the Med-Bay hangs the consent form he signed before launch. Reading the first two steadies his breathing.
- **Mission log.** The pause menu's **MISSION LOG** lists every objective by Sol, your expedition record, recovered audio logs and the keepsakes you've read.
- **Audio logs** from the crews of the crashed relay, the drill rig, the abandoned ARES-III outpost and the deep crater.
- **Survival needs.** Suit O2 and battery, hydration, nutrition, stamina, fatigue and sleep. The bunk won't let you skip a day's work.
- **Living plants.** Lettuce, wheat, basil, tomatoes, zinnias, marigolds, sunflowers, orchids and ferns, all modelled leaf by leaf.
- **Procedural audio.** Real-time synthesis in layers: wind on the hull that rises with a storm, hull creaks and groans, the life-support hum, the dosimeter's Geiger clicks, your heartbeat and breathing under stress, ducts ticking as they cool. No sound file repeats exactly, and there are no sound files at all.
- **Saving, settings and rebinding.** Autosave checkpoints, manual saves, and full settings for controls, camera, audio, display and gameplay.

Systems in depth: **[Gameplay.md](Documentation/Gameplay.md)**.

---

## Story

### The campaign

| Act | Sols | What happens |
|---|---|---|
| **I: Isolation** | 1–3 | Suit training, supply lockers, RTG and Comm-Relay checks, a free afternoon. Then the rover: calibration gates, seismic sensors, and the crashed relay satellite R-3 with its black box and a warning on tape |
| **II: Contamination** | 4–7 | Potassium iodide and CO2 scrubbing. An ice core from ICE-1, an order from "Earth Command" that A.R.I.A. says is forged, a deep core from the BETA drill rig, the serum, the abandoned ARES-III outpost and the deep crater. On Sol 6, the wreck of the **KESTREL**, the "dead" relay that forged those orders |
| **III: Collapse** | 8–11 | A solar storm and the EM shield, a hull breach, the CCTV, decrypting Directorate traffic and **choosing** where the RTG's power goes, salvage from the crashed lander, the wreck of the supply ship **MERIDIAN** on Sol 10, the last night |
| **IV: Climax** | 12 | Align the dish and transmit the truth to Earth |
| **Free roam** | 12+ | The station keeps running after the ending |

You are Dr. David Miller, 27, a synthetic biologist who grew up in his father's greenhouses and came to Mars to make things grow where nothing grows. Five crew were evacuated; he was asked to stay. The personnel file in the pause menu tells you who he is. The story tells you why he was really left behind. Characters, the organism and the epilogue: **[Lore.md](Documentation/Lore.md)**.

### Wreck missions

Three crash sites within rover range. You drive out, go inside on foot, and get out again through a different route when the way you came in collapses. All three are in the map from v0.2.1.

| Wreck | When | Inside |
|---|---|---|
| **KESTREL**, Directorate surveillance platform | Sol 6 | Pull the cipher core from the transmitter bay past a cracked RTG |
| **MERIDIAN**, ARES-III supply ship | Sol 10 | Reach the engine room for a waveguide and cryo-pump; the reactor shield is split |
| **TETHYS**, orbital tanker | Optional, from Sol 7 | A medical cache beside a leaking isotope tank. The A.R.I.A. Core's signal intercept picks up its distress loop |

Radiation is tracked as a dose. Bulkheads and the rover's hull shield you, and the hull shields less as it takes damage. The creature comes far more often inside the wrecks, and a higher dose makes it worse.

### In development: the next story update

The next major update rewrites the protagonist and the emotional core of the campaign. **Nothing in this list is in the current build yet.** The full version is on the wiki's [Lore & Story](Documentation/wiki/01-Lore-and-Story.md) page.

- **A father far from home.** An American engineer, dispatched to Mars from Caracas, leaves behind his wife and young daughter. His daughter has blood cancer, and this high-stakes contract is what pays for her blood transplant operation.
- **Cut off on Sol 2.** The quantum relays to Earth fail on the second Sol. His only anchors are his daughter's drawing, a single message from his wife, and A.R.I.A., his one companion: warm and supportive.
- **The creature as guilt.** The monster becomes a projection of his fear, guilt and doubt. It speaks: *"You left them there."* *"You won't make it."* *"It wasn't worth it."* It escalates across the Sols and comes to him in his bunk in the crew quarters. In the wrecks it already hunts you; the update gives it these words.
- **Same structure.** The 12-Sol arc (about 8 hours), the two-floor base, the rover and cargo loop, the daily routine tasks and the CCTV horror stay.

Progress on this is tracked in the [roadmap](#roadmap).

---

## Controls

All keys can be rebound in **Settings & Controls** (main menu or pause menu).

### On foot

| Key | Action |
|---|---|
| W A S D / Mouse | Move / look |
| Space / Left Shift / C | Jump / sprint (uses stamina) / crouch (vents) |
| E | Interact · hold for longer actions |
| Left mouse / Right mouse | Use tool or fire / secondary action (Glock fire selector) |
| R | Reload |
| 1 / 2 / 3 / 4 | Glock-18 · weld/sealant gun · torque wrench · dosimeter |
| 5 / 6 | Drink · eat |
| X | Holster · put down a carried sample or crate |
| H | Med-kit: tap to select, hold to inject |
| Q | O2 canister |
| B | Deploy a surface beacon |
| T | Talk to A.R.I.A. (type, Enter to send, Tab for suggestions, F1–F3 quick replies, Esc to close) |
| G / N / M | Wrist computer / waypoints / tactical map |
| I or Tab | Inventory |
| F | Helmet lamp |
| U | Minimal HUD |
| Esc | Pause menu |

### RV-1 tracked rover

| Key | Action |
|---|---|
| E | Board (suit on, hands free) · exit (when stopped) · at the rear: open the cargo hatch, lift a core out or stow it |
| W / S | Forward / reverse |
| A / D | Steer. At a standstill the tracks counter-rotate and the rover pivots |
| Mouse | 360° free-look |
| V | Cab or chase camera |
| Shift | Low / high gear |
| R (hold) | Tool arm at a site: drill, deploy a sensor or salvage (within about 25 m) |
| L / M | Headlights / tactical map |

---

## Screenshots

| | |
|---|---|
| ![RV-1 pulling up to the KESTREL crash site](Documentation/media/wreck-kestrel.jpg) | ![The mission log in the pause menu](Documentation/media/mission-log.jpg) |
| *The KESTREL: a "dead" surveillance platform, still transmitting* | *The mission log: every Sol's objectives and the keepsakes you've found* |
| ![Mom's handwritten letter on the bunk shelf](Documentation/media/keepsake-letter.jpg) | ![June's crayon drawing taped up in the bunk](Documentation/media/keepsake-drawing.jpg) |
| *Keepsakes: Mom's letter, smuggled to Mars on real paper* | *June's drawing: "UNCLE DAVEY ON MARS. WE WAVE EVERY NITE."* |
| ![Observation Deck on Floor 2](Documentation/media/observation-deck.jpg) | ![Inside the rover cab](Documentation/media/rover-cab.jpg) |
| *Floor 2: the Observation Deck's panoramic viewport* | *Inside RV-1's cab: yoke, gauges and storm radar* |
| ![The medicine synthesis task](Documentation/media/task-synthesis.jpg) | ![RV-1 on the surface](Documentation/screenshots/rv1-rover.png) |
| *Mixing the anti-parasitic serum at the Med-Bay synthesizer* | *RV-1 "Mule" and its dashboard* |
| ![Something crawls out of a ceiling vent](Documentation/screenshots/vent-crawler.png) | ![A round goes through the creature and breaches the hull](Documentation/screenshots/hull-breach.png) |
| *Something crawls out of the Bio-Dome ceiling vent* | *"There was nothing there": the round holed the hull instead* |
| ![EVA Prep with the Glock-18 drawn](Documentation/screenshots/eva-prep-glock.png) | ![Main menu](Documentation/screenshots/main-menu.png) |
| *EVA Prep: Glock-18, wrist computer and belt HUD* | *Main menu: Mars through the MTV Odysseus viewport* |

---

## Building from source

For developers. Players only need the [download](#download--play).

**Requirements:** Windows 10/11 64-bit, **Unreal Engine 5.3**, **Visual Studio 2022** with *Game development with C++* and the **MSVC v14.44.35207** toolset (pinned in `*.Target.cs`, because UE 5.3 doesn't support the 14.5x toolset in VS 2026), and **Git LFS** (the main map is about 225 MB).

```bash
git lfs install
git clone https://github.com/Lit4alrt7/ARES-VI.git
cd ARES-VI
```

1. Right-click `MarsSurvival.uproject` → **Generate Visual Studio project files**.
2. Open `MarsSurvival.sln`, choose **Development Editor | Win64**, and build. Or open the `.uproject` and accept the rebuild prompt.
3. The editor opens on `/Game/MarsSurvival/Maps/AresStation`. Press **Play**.

If the materials or the map are missing (for example after a clone without LFS), rebuild them with **Tools → Execute Python Script →** `Content/Python/setup_mars_project.py`.

**Release tooling**

| Script | Does |
|---|---|
| `Scripts/Package-Windows.ps1` | Builds, cooks and packages a Shipping build into `Release\`, with `VERSION.txt`, `release-info.json`, the zip and a SHA-256 checksum |
| `Scripts/New-Torrent.ps1` | Makes a web-seeded `.torrent` and a magnet link for the zip |
| `Scripts/Publish-Release.ps1` | Creates or updates the GitHub Release and uploads the zip, checksum, torrent, magnet link and any extra files (the teaser) |
| `Scripts/Capture-Media.ps1` | Captures fresh screenshots, GIFs and smooth 24 fps gameplay clips from the game, unattended |
| `Scripts/Build-Trailer.ps1` | Cuts the README gameplay GIF, the trailer thumbnail and the teaser video from the captured clips |

Details: [Releasing.md](Documentation/Releasing.md) and [Distribution.md](Documentation/Distribution.md).

**Technologies**

| Area | Technology |
|---|---|
| Engine | Unreal Engine 5.3 |
| Language | C++ (gameplay, UI, audio, world generation), Python (editor bootstrap) |
| Plugins | `ProceduralMeshComponent`, `PythonScriptPlugin`, `EditorScriptingUtilities` |
| Rendering | Custom PS1 post-process and surface materials; Lumen, Virtual Shadow Maps, AA and motion blur off |
| Audio | Real-time procedural synthesis; A.R.I.A. speaks through the Windows speech API (SAPI 5) |
| Platform | Windows 64-bit |

The `Open_MarsSurvival.bat` and `Play_MarsSurvival.bat` launchers contain hard-coded `D:\` paths. Edit them for your machine.

---

## Roadmap

- [x] 12-Sol campaign, epilogue and free roam
- [x] Two-floor station, roof access, maintenance shaft
- [x] RV-1 tracked rover, drill rig, physical cargo and crating
- [x] CCTV security monitor, hands-on tasks, creature encounters
- [x] Windows release packaging with checksums, and a capture pipeline for README media
- [x] Irradiated wreck missions: KESTREL, MERIDIAN and the optional TETHYS, with the sites in the map (v0.2.1)
- [x] Game-feel pass: surface footsteps, suit weight and landings, interaction feedback, clean screen exits, layered ambience (v0.2.1)
- [x] Keepsakes, the pause-menu mission log, shadow quality setting (v0.2.1)
- [x] Gameplay teaser and a smooth 24 fps capture pipeline for clips (v0.2.1)
- [ ] **Story update:** the Caracas family storyline, the guilt-voiced creature, bunk encounters ([details](#in-development-the-next-story-update))
- [ ] **Full trailer** with the story update's scenes (the teaser is in [Gameplay in motion](#teaser))
- [ ] **Full-campaign playtest** and pacing pass (feedback welcome via [issues](https://github.com/Lit4alrt7/ARES-VI/issues/new/choose))
- [ ] Optional comm-window timer (`AMarsGameMode::CommWindowMinutes`, currently off)
- [ ] Custom intro music (`Content/Audio/IntroTheme.wav`; a procedural theme plays until then)
- [ ] Portable launcher scripts (no hard-coded paths)

Phases, milestones and the release checklist: **[Project roadmap](Documentation/Project-Roadmap.md)**.

---

## Project structure

```
ARES-VI/
├── MarsSurvival.uproject
├── INSTALL.md                  Player guide: download, unzip, launch, troubleshoot
├── CHANGELOG.md                What changed in each release
├── CONTRIBUTING.md             Workflow and code conventions
├── SECURITY.md                 How to report a vulnerability
├── Config/                     Engine, game and input settings
├── Content/
│   ├── MarsSurvival/Maps/      AresStation.umap (Git LFS)
│   ├── MarsSurvival/Materials/ PS1 post-process, surface, glass, CCTV screen, phantom
│   ├── MarsSurvival/Meshes/    Bevelled base shapes every prop is built from
│   ├── Python/                 setup_mars_project.py (editor bootstrap)
│   └── UI/                     Splash logo and poster
├── Source/MarsSurvival/
│   ├── AI/                     A.R.I.A.: reports, local dialogue core, optional online mode
│   ├── Audio/                  Procedural synth, audio manager, A.R.I.A.'s voice
│   ├── Base/                   Habitat modules (pressure, thermal, seals, CO2)
│   ├── Core/                   Game mode, narrative director, lore, hints, saves, settings, tutorial
│   ├── Equipment/              Glock-18, bullets, tools, impact FX
│   ├── Hallucination/          Hallucination director and the creature
│   ├── Items/                  Item types, inventory, pickups
│   ├── Player/                 Character, biometrics, EVA suit, fatigue, viewmodel
│   ├── Props/                  Procedural prop and plant builders
│   ├── Rendering/              Retro post-process driver
│   ├── Stations/               Terminals, CCTV bank, packaging unit, upper-deck stations, recreation
│   ├── UI/                     HUD, menus, A.R.I.A. terminal, CCTV monitor, tasks, arcade, epilogue
│   ├── Vehicles/               RV-1 tracked rover
│   └── World/                  Generators, environment, storms, ladders, roof, vents, doors, breaches, rover sites, audio logs
├── Scripts/                    Packaging, torrent, publishing (release and wiki), media capture, teaser cut, A.R.I.A. online-mode setup
├── Documentation/              Design and technical docs, roadmap, wiki/ (5 pages), media/, screenshots/
└── .github/                    Issue forms (bug, playtest, idea) and the pull request template
```

## Documentation

| Document | Contents |
|---|---|
| [INSTALL.md](INSTALL.md) | Player guide for the downloadable build |
| [CHANGELOG.md](CHANGELOG.md) | What changed in each release |
| [Wiki](Documentation/wiki/Home.md) | Lore & story, gameplay & systems, project details, download & controls, FAQ |
| [Project roadmap](Documentation/Project-Roadmap.md) | Phases, milestones, release readiness |
| [Gameplay](Documentation/Gameplay.md) | Systems in depth: story steps, disease, habitat, creature, tasks, rover, saving |
| [Lore](Documentation/Lore.md) | Characters, the organism, the Directorate and the epilogue |
| [A.R.I.A.](Documentation/ARIA-Integration.md) | Voice, conversation terminal, personality settings, offline core and optional online mode |
| [Architecture](Documentation/Architecture.md) | Code layout and how the main classes connect |
| [Developer tools](Documentation/Developer-Tools.md) | Console commands, launch flags, media capture, Python bootstrap |
| [Releasing](Documentation/Releasing.md) | Packaging, testing and publishing a build |
| [Distribution](Documentation/Distribution.md) | Direct links, mirrors, torrent and checksums |
| [CONTRIBUTING.md](CONTRIBUTING.md) | Workflow and code conventions |
| [Contributing & settings](Documentation/Contributing-and-Settings.md) | Pull request standards and the recommended repository settings |
| [Quality & security](Documentation/Quality-and-Security.md) | Build hygiene, release safety, secrets · [SECURITY.md](SECURITY.md) for reporting |

---

*ARES-VI is created by [Lit4alrt7](https://github.com/Lit4alrt7).*
