# Developer tools

## Console commands

Open the console with the backtick key (`` ` ``) during play.

| Command | Effect |
|---|---|
| `MarsSetStage 0-4` | Jump the disease to the middle of a stage, to demo the hallucinations |
| `MarsEquip 1-6` | Use a belt slot |
| `MarsTurn <yaw>` | Set the view yaw in degrees |
| `MarsSpawnPhantom` | Project a phantom 7 m ahead, to demo the ballistic awakening |
| `MarsEncounter` | Force the next creature encounter (vent crawler indoors, stalker outside, road ghost in the rover) |
| `MarsFire` | Fire the equipped weapon once |
| `MarsFeedGhost <feed>` | Put the creature on a CCTV feed |
| `MarsShowScan` | Open the visual Med-Bay diagnostic panel |
| `MarsStoryStep <n>` | Jump the campaign to story step `n` (0–72) |
| `MarsSkipTutorial` | Skip suit training |
| `MarsSetHour <h>` | Set the station clock |
| `MarsGoTo <module> <x> <y> <yaw> [pitch]` | Teleport inside a module (yaw relative to the module, optional look pitch) |
| `MarsUse <seconds>` | Press, or hold, E on whatever you are looking at |
| `MarsDoffSuit` | Take the suit off |
| `MarsRoverTo <tag> [standoff]` | Move the rover next to a surface site (for example `ICE_1`, `DRILL_BETA`, `CRATER`). With a standoff in cm it parks that far clear of the site's west edge, facing it (used for wreck shots) |
| `MarsPlayLog <tag>` | Play an audio log (`LOG_R3`, `LOG_BETA`, `LOG_ARES3`, `LOG_CRATER`) |
| `MarsMap` | Toggle the tactical map |
| `MarsAria <text>` | Open the A.R.I.A. terminal and send a line (`+` for spaces, e.g. `MarsAria how+am+I?`) |
| `MarsEpilogue [page]` | Win the campaign now and play the epilogue; with it open, jump to a page |
| `MarsHoldFire <seconds>` | Hold the primary action of the item in hand (welding tests) |
| `MarsAriaProbe` | Run a scripted chat through A.R.I.A.'s local core and log the transcript (`ARIA PROBE` in the log), then one Earth-archive morale line per trigger (`ARIA MORALE`) |
| `MarsMorale <trigger>` | Make A.R.I.A. say an Earth-archive morale line now (`fear`, `tired`, `lonely`, `sick`, `breach`, `air`) |
| `MarsMinigame <0-5>` | Open a hands-on task: 0 watering, 1 running, 2 synthesis, 3 wiring, 4 unpacking, 5 scanner |
| `MarsCctv <1-6>` | Open the fullscreen security monitor on a camera (run it again to switch) |
| `MarsLookAt <class> [n] [cm]` | Stand clear of the n-th actor whose class name contains the text and look at it (for example `MarsLookAt Planter 2`, `MarsLookAt WateringCan`) |
| `MarsHatch [item]` | Load a sample into RV-1's cargo bay (optional), stand at the rear hatch and work it (for example `MarsHatch IceCoreSample`) |
| `MarsCarry <item> <0/1>` | Put a sample in your arms by item enum name, crated or not (for example `MarsCarry DeepCoreSample 1`) |
| `MarsVoiceSamples` | Render five A.R.I.A. lines with the old flat delivery and the current voice to `Saved/VoiceSamples/aria_<n>_before.wav` / `_after.wav`, and log the prosody markup (`VOICE XML`) |
| `MarsVentView <hatch> <side>` | Stand in front of vent hatch 0 or 1 and look at it: side 0 from the room, 1 crouched inside the shaft |
| `MarsVentFault <0-3>` | Break the nearest vent hatch: 0 repair, 1 jammed actuator, 2 airflow fault, 3 damaged grille |
| `MarsVentAmbush` | Crouch just inside the maintenance shaft and start the creature ambush |
| `MarsResetHints` | Forget which situations A.R.I.A. has already explained, so the one-time hints come back |
| `MarsRoute <module> <points>` | Walk a waypoint path the way a player would (steering and W only), in the module's local frame. Points are `x,y[,z]` separated by `/`; a trailing `c` crouches for that leg and `e` presses E on arrival (for example `MarsRoute V-2 0,200e/0,120c/0,40c`). Logs each waypoint, `MarsRoute DONE`, or `MarsRoute STUCK` after 4 s without progress |
| `MarsAuditDoors` | List every solid object standing in a doorway or a floor/ceiling opening |
| `MarsAuditProps` | Build every prop kind and list parts that touch nothing else (floating pieces) |
| `MarsPick <x> <y>` | List every visible mesh on the view ray through that screen pixel, nearest first, including meshes without collision. Use it to find out what an object on screen is |
| `MarsDisturb [kind]` | Make the base director act now: 0 power reroute, 1 light stutter, 2 sounds in the room, 3 equipment shift, 4 hatch jam; no argument lets the director pick |
| `MarsTension` | Log the base director's state (escalation, comfort, shock, tension, next disturbance, favourite room) and the claustrophobia readings (cramped, dread, FOV narrowing, steadying) |
| `MarsPause` | Open or close the pause menu (with `-AutoMissionLog` it opens on the mission log) |
| `MarsDrop <cm>` | Lift the crew member straight up and let go, to test landing weight. Each landing logs `Landed: <speed> cm/s, weight <0-1>, surface <n>` |
| `MarsDoseSpike <mSv/h>` | Add a hazard dose rate (0 clears it). Use it with a minigame or the CCTV open to test the interrupt guard (`Screen interrupted: ...` in the log) |

## Launch flags

Pass these on the command line, for example in `Play_MarsSurvival.bat` or **Additional Launch Parameters** in the editor.

| Flag | Effect |
|---|---|
| `-NoBriefing` | Skip the intro briefing |
| `-StartAt=<module>` | Teleport into the first module whose name contains the text, for example `-StartAt=MED` |
| `-AutoShot=<t1>,<t2>,…` | Take in-engine screenshots at the given times (saved to `Saved/Screenshots`) |
| `-AutoClip=<start>,<seconds>` | Save every rendered frame in that window to `Saved/Screenshots/Clip/frame_NNNNN.png`, then log `AutoClip done`. Pair with `-BENCHMARK -FPS=24 -UseFixedTimeStep` for smooth, game-timed frames |
| `-AutoSpin` | Rotate the view while auto-shooting |
| `-AutoPauseAt=<t>` | Open the pause menu after `t` seconds |
| `-OpenSettingsAt=<t>` | Open the settings panel on the main menu after `t` seconds |
| `-AutoEquip=<slot>` | Equip a belt slot on spawn |
| `-AutoBoard` | Board the RV-1 rover two seconds after spawn |
| `-AutoDrive` | Make the boarded rover drive itself |
| `-AutoCab` | Start the rover in the cab camera |
| `-AutoTool` | Run the rover's tool arm automatically when a site is in range |
| `-AutoLookAround` | Sweep the rover free-look camera |
| `-EvaUnlocked` | Unlock EVA and the rover without playing the early story |
| `-DevCmdAt=<t> -DevCmd=<cmd>` | Run a console command at time `t` (also `-DevCmd2At`/`-DevCmd2` up to `-DevCmd9`). Underscores become spaces and `\|` separates several commands, for example `-DevCmd=MarsTension\|MarsDisturb_0` |
| `-LogFps` | Log the frame rate, the worst frame, the current module and the cramped / dread / base-tension readings every second |
| `-AutoRecAt=<t>` / `-AutoRecPlay` | Open the rec console, and start the arcade game |
| `-AutoWrist` | Raise the wrist computer on spawn |
| `-EpiloguePage=<n>` | Open the epilogue on page `n` (timers freeze while it pauses the game) |
| `-AutoPersonnel` | Show the personnel file when the pause menu opens |
| `-RenderOffScreen` | Engine flag: render without a window. Use it for capture runs so the game window never takes keyboard focus |
| `-SolarStormAt=<t>` | Start the catastrophic solar storm warning `t` seconds after play begins |
| `-AutoMinigame` | Hands-on tasks play themselves (all six) |
| `-NoHintSave` | A.R.I.A.'s one-time hints are remembered for this session only, so test runs don't use up the player's hints |
| `-LogSteps` | Log every footstep: count, surface (0 deck, 1 regolith, 2 duct, 3 grating, 4 wreck), gain and module |
| `-AutoMissionLog` | Show the mission log when the pause menu opens |

These flags exist for screenshots and demos. Read the code that handles each one (search for `FParse::` in `Source/`) before relying on exact behaviour.

## Python bootstrap

`Content/Python/setup_mars_project.py` runs inside the editor and creates:

- `M_PS1_PostProcess`: pixelation, Bayer dither, palette quantisation, CRT scanlines and aperture mask, chromatic aberration, hallucination warp, Cherenkov flash, hypoxia grey-out
- `M_PS1_Surface`: vertex snapping ("jitter"), affine texture warping, and the surface patterns that props pick automatically from their colour (worn paint, brushed metal, rubber)
- `MI_HullPanel`, `MI_MarsRegolith`, `MI_MarsRock`
- `SM_BevelCube`, `SM_BevelCylinder`: chamfered 100 cm cube and cylinder that every prop part is built from
- `M_Phantom`: translucent hallucination silhouette
- the `AresStation` map

You can run it from the editor:

**Tools → Execute Python Script…** → `Content/Python/setup_mars_project.py`

Or headless:

```powershell
UnrealEditor-Cmd.exe MarsSurvival.uproject -run=pythonscript -script="<path>\Content\Python\setup_mars_project.py" -unattended -nop4 -nosplash
```

Running it again rebuilds existing assets in place and recreates the map.

## Capturing screenshots and GIFs

`Scripts\Capture-Media.ps1` refreshes the README media without anyone at the keyboard. Each scene starts the game off-screen (`-RenderOffScreen -nosound`) with the launch flags above. The script waits for the last `AutoShot` line in the log, closes the game and copies the frames to `Documentation\media\<scene>-NN.png`. Scenes marked as GIFs are turned into `Documentation\media\<scene>.gif` with ffmpeg (128-colour palette, 640 px wide, about 2–4 MB).

```powershell
powershell -ExecutionPolicy Bypass -File Scripts\Capture-Media.ps1                       # every scene
powershell -ExecutionPolicy Bypass -File Scripts\Capture-Media.ps1 -Scenes rover-drive,cctv
```

| Scene | Shows |
|---|---|
| `rover-drive` (GIF) | RV-1 driving itself across the surface, chase camera |
| `rover-cab` | The rover cockpit view |
| `rover-drill` (GIF) | The drill rig working at the crater site |
| `cctv` | The fullscreen security monitor at disease stage 3, with the creature on a feed |
| `observation-deck` | Floor 2, the Observation Deck scanner and viewport |
| `rover-orbit` (GIF) | The chase camera orbiting RV-1 on the vehicle bay (`-AutoLookAround`) |
| `rover-bay` | Twelve stills around the docked rover. Frame 01, with the domes behind, is the source of `banner.jpg` |
| `minigame-synthesis` | The medicine synthesis task |
| `minigame-watering` (GIF) | The watering task playing itself |
| `wreck-kestrel` | RV-1 at the KESTREL crash site, chase camera orbiting |
| `keepsakes` | Reading Mom's letter and June's drawing in SEC-07; the MD-7B clipboard in the Med-Bay |
| `mission-log` | The pause menu's MISSION LOG page, mid-campaign |
| `clip-rover`, `clip-wreck`, `clip-station`, `clip-watering`, `clip-cctv`, `clip-creature` | 24 fps gameplay clips (see below) |

### Smooth clips

Scenes with a `Clip = @(start, length)` entry record **every frame** instead of timed stills. The script launches the game with `-AutoClip=<start>,<length> -BENCHMARK -FPS=24 -UseFixedTimeStep`: the engine advances exactly 1/24 s of game time per frame, however long each frame takes to render and save, so the result plays back smoothly at 24 fps. Frames go to `Saved\MediaClips\<scene>\` and are encoded to `Saved\MediaClips\<scene>.mp4` (H.264) plus a still `<scene>.jpg`. `Saved\` is git-ignored, so clips never bloat the repository.

`Scripts\Build-Trailer.ps1` then cuts them:

| Output | What |
|---|---|
| `Documentation\media\gameplay-demo.gif` | ~14 s loop for the README: rover, station, a task, the CCTV, a wreck, the creature |
| `Documentation\media\trailer-thumbnail.jpg` | The README's trailer slot image |
| `Release\ARES-VI-Teaser.mp4` | ~35 s teaser with title cards (ffmpeg `drawtext`) and a synthesized wind-and-drone bed. Attach it to the release |

The edit lists (which clip, from where, for how long, and the card texts) are at the top of the script. Options: `-GifWidth`, `-GifFps`, `-Silent`, `-Font`.

The README banner (`Documentation/media/banner.jpg`) is `rover-bay-01.png` shifted right, faded to black on the left, with the title set in Segoe UI Black and Consolas, rendered with an ffmpeg `drawtext` filter graph.

It needs a compiled Development Editor target and ffmpeg (`winget install Gyan.FFmpeg`). Options: `-Width/-Height` (capture size), `-GifWidth`, `-KeepFrames` (keep every GIF frame as PNG), `-TimeoutSeconds`. Look at the results before you commit them. A scene whose timing no longer fits the game just needs new `Shots` times in the script's catalogue.

## Logging

Everything game-specific logs under the `LogMarsSurvival` category. Logs are written to `Saved/Logs/`.

## Toolchain note

Both `MarsSurvival.Target.cs` and `MarsSurvivalEditor.Target.cs` pin:

```csharp
WindowsPlatform.CompilerVersion = "14.44.35207";
```

UE 5.3 does not support MSVC 14.5x (VS 2026). Install the 14.44 toolset through the Visual Studio Installer, or change this line to a 14.3x/14.4x toolset you have.
