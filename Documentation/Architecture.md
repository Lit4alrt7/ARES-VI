# Architecture

ARES-VI is a single C++ runtime module, `MarsSurvival`, on Unreal Engine 5.3. Almost everything is generated in code: the station layout, props, terrain, audio and UI. The only content assets are a handful of materials (created by the Python bootstrap script), the `AresStation` map, and two splash images.

## High-level flow

```
AMarsGameMode
 ├─ USplashIntroWidget        PARADOX logo → team poster → main menu (procedural Mars globe)
 ├─ UIntroBriefingWidget      archival briefing
 ├─ AMarsTutorialManager      4-step suit training card
 ├─ UMarsNarrativeDirector    3-chapter story, objectives, escalation
 └─ UMarsSaveGame             checkpoints / manual saves

World subsystems (tick every frame)
 ├─ UMarsEnvironmentSubsystem  Sol clock, temperatures, dust storms, solar particle events
 ├─ UMarsStationSubsystem      module registry, RTG power grid, alerts, Earth-contact win state
 ├─ UMarsNarrativeDirector     current objective + wayfinding target
 ├─ UAriaSubsystem             telemetry → offline report (or optional online uplink) → A.R.I.A. message
 ├─ UMarsBaseManager           power, oxygen, integrity and stockpiles; applies their consequences
 └─ UMarsSolarStormManager     rare catastrophic solar storms (warning → active → subsiding)

AMarsCharacter (player)
 ├─ UPlayerBiometricsComponent   physiology, disease stages, hallucination intensity
 ├─ UPlayerFatigueComponent      awake-time fatigue, sleep
 ├─ UEVASuitComponent            suit O2, LiOH CO2 scrubbing, battery/heater
 ├─ UMarsInventoryComponent      items and counts
 ├─ UHallucinationDirectorComponent  turns hallucination intensity into phantoms, sounds, flashes
 ├─ URetroPostProcessComponent   drives the PS1 post-process material from physiology
 ├─ UMarsAudioManager + UMarsProceduralSynth   real-time procedural audio
 ├─ UAriaVoiceComponent          A.R.I.A. synthetic voice
 └─ UMarsSuitViewmodel           first-person arms / wrist computer
```

## Source folders

| Folder | Key classes | Responsibility |
|---|---|---|
| `AI/` | `UAriaSubsystem`, `FAriaDialogueCore`, optional online client | Builds telemetry and requests reports periodically and on events. Generates offline reports and conversation (with the Earth archive and morale support), with an optional online client. See [ARIA-Integration.md](ARIA-Integration.md). |
| `Audio/` | `UMarsProceduralSynth`, `UMarsAudioManager`, `UAriaVoiceComponent`, `MarsSpeech` | Stereo synthesis on the audio render thread. No sound assets. Optional `Content/Audio/IntroTheme.wav`. Every one-shot gets its own playback speed, level and timbre variant (`FVoice::Rate`/`Var`); footsteps alternate feet with heel and toe on deck or regolith; the ambience under the hum drifts, ticks and clunks. `MarsSpeech` renders and humanizes speech (prosody markup, inhales, pitch drift). |
| `Base/` | `AMarsBaseModule`, `AAirlockModule`, `ABioDomeModule`, `AMedicalBayModule`, `ACommRelayModule` | Pressurised compartments: pressure, thermal, seals, CO2, hull damage and repair. |
| `Core/` | `AMarsGameMode`, `MarsHints`, `UMarsNarrativeDirector`, `UMarsSaveGame`, `AMarsTutorialManager`, `AMarsHUD`, `MarsTime`, `MarsUserSettings` | Mission rules, story, saving, settings, shared simulation clock. `MarsHints`: A.R.I.A.'s one-time situation hints (kept in the user settings). |
| `Equipment/` | `AMarsEquipment`, `AFuturisticGlock18`, `AMarsBullet`, `AWeldSealantTool`, `ATorqueWrenchTool`, `ARadiationDosimeter`, `AMarsImpactFX` | Hand-held tools and the weapon. Bullets are physical actors that damage modules. |
| `Hallucination/` | `UHallucinationDirectorComponent`, `AHallucinationPhantom`, `AMarsPhantomActor` | Phantoms, neglect-driven encounters (peeker, vent crawler, stalker, road ghost), phantom damage and the "ballistic awakening". |
| `Items/` | `EMarsItemType`, `UMarsInventoryComponent`, `UMarsItemLibrary`, `AMarsPickup` | Item definitions and pickups. |
| `Player/` | `AMarsCharacter`, `UPlayerBiometricsComponent`, `UEVASuitComponent`, `UPlayerFatigueComponent`, `UMarsSuitViewmodel` | The player and their body. |
| `Props/` | `AMarsPropBuilder`, `FMarsFloraBuilder` | Builds every machine and item model procedurally in a PS1 style. `FMarsFloraBuilder` grows plants (ten species) as one procedural mesh per actor at BeginPlay, with per-vertex colour and a section per surface finish; racks grow their crops this way, and floor furniture gets a two-layer contact shadow. A hard-surface detail pass adds instanced bolts and gasket seams to large panels, and each part's material picks a surface pattern (worn paint, brushed metal, rubber) from its colour. Box and cylinder parts use `SM_BevelCube` / `SM_BevelCylinder` (chamfered drop-ins for the engine shapes, built by `UMarsEditorScriptLibrary::BuildBevelShapes` from the setup script). Shade part colours with `AMarsPropBuilder::ScaleRGB`, never `Color * K`: that scales alpha too, and alpha below 1 makes a part glass. |
| `Rendering/` | `URetroPostProcessComponent` | Feeds `M_PS1_PostProcess` parameters: pixel size, colour levels, dither, scanlines, hallucination, panic, Cherenkov flash, dust storm, hypoxia. |
| `Stations/` | `AMarsStationBase` + ~20 subclasses, `AMarsSaveTerminal`, `AMarsPackagingUnit`, `AMarsCctvBank` | Interactive machines with live in-world screens and cable harnesses. The packaging unit seals carried samples into crates; the CCTV bank renders six camera feeds. |
| `UI/` | `UMarsPlayerHUD`, `USplashIntroWidget`, `UIntroBriefingWidget`, `UMarsPauseMenuWidget`, `FMarsSettingsPanel`, `UMarsMinigameWidget`, `UMarsCctvWidget`, `MarsUIStyle` | All UI, drawn in C++ (Slate/UMG), including the six hands-on tasks (watering, running, synthesis, wiring, unpacking, scanner; split across `MarsMinigameWidget.cpp`, `MarsMinigameRoutine.cpp` and `MarsMinigameLab.cpp`) and the fullscreen CRT security monitor. |
| `Vehicles/` | `AMarsTrackedRover` | RV-1 tracked rover pawn: differential skid steer, track links laid along a sprocket–road-wheel–idler path, bogies, terrain-following pitch/roll, cab and chase cameras, a seated driver figure with IK arms on the yoke, a cockpit with live gauges, battery and O2, a rail-mounted drill rig and a rear cargo hatch. |
| `World/` | `AMarsStationGenerator`, `AMarsTerrainGenerator`, `AMarsSurfaceGenerator`, `UMarsEnvironmentSubsystem`, `UMarsStationSubsystem`, `UMarsBaseManager`, `UMarsSolarStormManager`, `ASurfaceBeacon`, `ARadiationHazardZone`, `AMarsWaypointTrail`, `AMarsShuttle`, `ARoverTaskSite`, `AMarsAudioLog`, `AMarsHullBreach`, `AMarsCargoCrate`, `AMarsHydroponicPlanter`, `AMarsWateringCan`, `AMarsVentHatch` | Station and surface generation, environment, navigation aids, rover sites (calibrate, sensor, drill, salvage), audio logs, sealable hull breaches, set-down sample crates, planters (pots, troughs, raised beds), the Bio-Dome watering can, and the maintenance-shaft vent hatches (two-sided buttons, jams, airflow faults, damage, the shaft ambush). `AMarsShuttle` is the supply shuttle in the opening scene. |

## Station layout

`AMarsStationGenerator` builds the base as a closed ring with a maintenance shortcut:

```
 J-4 ---- [SEC-05 MED-BAY] ---- [SEC-06 STORAGE & COMM] ---- J-3
  |                                     ||                      |
RING CORRIDOR R-1               MAINTENANCE DUCT M-1      [SEC-04 XENOLAB]
  |                              (crouch to enter)               |
 J-1 ---- [SEC-02 EVA PREP] ---- [SEC-03 BIO-DOME] ----------- J-2
  |
[SEC-01 AIRLOCK] (viewport window -> shuttle pad) -> surface
```

SEC-07 Crew Quarters holds the bunk. The surface generator places three story points of interest at roughly 0.8, 1.1 and 1.4 km from the base: relay R-3, the ice-core drill rig and the ARES-III outpost.

## Key patterns

- **Game-time simulation.** Physical systems run in accelerated game time through `MarsTime` (default 60×: 1 real second = 1 game minute, 1 Sol = 24 real minutes). Rates in code are expressed per game hour.
- **Telemetry strings.** Modules and biometrics expose `GetTelemetryReport()`. These are the only facts A.R.I.A. sees. Hallucination intensity is deliberately left out.
- **Event delegates.** Modules broadcast `OnHullPunctured`, `OnHullBreached`, `OnDecompressionStarted`, `OnPressureCritical`, and so on. Biometrics broadcast stage changes, critical vitals, phantoms and flashes. UI, audio and A.R.I.A. subscribe to these.
- **Story reporting.** Gameplay code calls `UMarsNarrativeDirector::Report(this, "EventName")` to complete objectives. Some steps poll a world condition instead.
- **Interaction.** Stations implement `IMarsInteractable` with `Interact` (tap E) and `InteractHold` (hold E). Hands-on jobs call `AMarsGameMode::OpenMinigame(Game, Title, Callback)`; the callback runs the station's result only on success.
- **Carrying.** `AMarsCharacter::BeginCarry` puts a heavy sample (raw or crated) in both hands: a held model on the camera, slower walking, and no weapons, tools, consumables or inventory until `EndCarry` or `SetDownCarried`.
- **Saving.** `UMarsSaveGame` exports each saveable object's `UPROPERTY` values as text, plus inventory, story progress, logs and remaining pickups.

## Content and configuration

| Path | Purpose |
|---|---|
| `Config/DefaultEngine.ini` | Default map `AresStation`, game mode `MarsGameMode`, renderer settings for the PS1 look (no AA, motion blur, bloom, Lumen or VSM) |
| `Config/DefaultGame.ini` | Display title "ARES-VI", A.R.I.A. client config (model, effort, fallbacks) |
| `Config/DefaultInput.ini` | Default action/axis key mappings |
| `Content/Python/setup_mars_project.py` | Rebuilds the materials and the map. Run it again any time |
| `Content/MarsSurvival/Materials/` | `M_PS1_PostProcess`, `M_PS1_Surface`, `M_Glass`, `M_Phantom`, `MI_HullPanel`, `MI_MarsRegolith`, `MI_MarsRock` |
| `Content/UI/` | `ParadoxLogo`, `ParadoxTeamPoster` (source JPGs in `Content/UI/Source/`) |
