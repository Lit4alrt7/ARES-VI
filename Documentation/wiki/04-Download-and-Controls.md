# Download & Controls

## Download

### ⬇ [ARES-IV-Win64.zip](https://github.com/Lit4alrt7/ARES-VI/releases/latest/download/ARES-IV-Win64.zip)

That link always serves the newest release. Older versions, release notes and checksums: **[Releases](https://github.com/Lit4alrt7/ARES-VI/releases)**.

1. **Download** the zip (182 MB for v0.2.0). You don't need Unreal Engine.
2. **Extract it.** Right-click → **Extract All…** → a normal folder such as `Documents\Games`. Don't run the game from inside the zip.
3. **Play.** Open the `ARES-IV` folder and double-click **`ARES-IV.exe`**.

> **v0.2.0 note:** the story stops at Sol 6 in this build. Details in the [FAQ](05-FAQ-and-Troubleshooting.md#the-story-wont-continue-on-sol-6).

| Requirement | |
|---|---|
| OS | Windows 10 or 11, 64-bit |
| GPU | DirectX 11 or 12 |
| Memory | 8 GB RAM |
| Disk | About 1 GB free |
| Input | Keyboard and mouse |

**Windows SmartScreen** may say "Windows protected your PC" because the build isn't code-signed. Click **More info → Run anyway**.

**Check the file (optional).** Each release lists a SHA-256 checksum. In PowerShell, in the folder with the zip:

```powershell
Get-FileHash .\ARES-IV-Win64.zip -Algorithm SHA256
```

If it doesn't match the release page, download again. Mirrors and torrents, if any are ever published, will be listed on the release page. Only trust a copy whose checksum matches.

## First launch

1. Main menu → **BEGIN NEW MISSION**. An archival briefing plays.
2. You start suited in the SEC-01 Airlock while the supply shuttle leaves.
3. A suit-training card (top left) walks you through the inner hatch, the suit rack, the dosimeter, the Med-Bay and a cold seal.

Keys, mouse, FOV, audio, display and A.R.I.A.'s personality are under **SETTINGS & CONTROLS**. Every key can be rebound.

## On foot

| Key | Action |
|---|---|
| **W A S D** / Mouse | Move / look |
| **Space** / **Left Shift** / **C** | Jump / sprint (uses stamina) / crouch, needed in the vents |
| **E** | Interact. Hold for longer actions |
| **Left mouse** / **Right mouse** | Use tool or fire / secondary action |
| **R** | Reload |
| **1 / 2 / 3 / 4** | Pistol · weld and sealant gun · torque wrench · dosimeter |
| **5 / 6** | Drink · eat |
| **H** | Med-kit: tap to choose, hold to inject |
| **Q** | O2 canister |
| **X** | Holster, or put down what you're carrying |
| **B** | Deploy a surface beacon |
| **F** | Helmet lamp |
| **T** | Talk to A.R.I.A. |
| **G / N / M** | Wrist computer / waypoints on or off / tactical map |
| **I** or **Tab** | Inventory |
| **U** | Minimal HUD |
| **Esc** | Pause menu |

## RV-1 rover

| Key | Action |
|---|---|
| **E** | Board (suit on, hands free) · climb out (when stopped) · at the rear: open the cargo hatch, lift a core out, stow it back |
| **W / S** | Forward / reverse |
| **A / D** | Steer. Stopped, the tracks counter-rotate and RV-1 pivots |
| Mouse | 360° look |
| **V** | Cab view or chase camera |
| **Shift** | Low / high gear |
| **R** (hold) | Tool arm at a marked site, within about 25 m: drill, deploy a sensor, salvage |
| **L / M** | Headlights / tactical map |

## Security monitor

| Key | Action |
|---|---|
| **E** at the CCTV bank | Open the fullscreen monitor |
| **1–6**, **A / D**, or click the map | Switch camera |
| **Esc**, **E** or **Tab** | Close |

## Talking to A.R.I.A.

| Key | Action |
|---|---|
| **T** | Open the terminal. The station keeps running |
| Type, **Enter** | Send |
| **Tab** | Cycle suggested questions |
| **F1 / F2 / F3** | Quick replies: station, archive, playful |
| **Esc** | Close |

Try "What should I do next?", "Are we alone in here?", "tell me about Apollo 13", "inspire me" or "humour 30%".

## Task screens

Each task shows its own keys on screen. The short version:

| Task | Keys |
|---|---|
| Watering | Mouse or A/D to aim · hold Space or the mouse button to tilt · R refills at the tap |
| Running | A and D alternately on the beat · W/S belt speed |
| Synthesis | Hold 1/2/3 to dose · Space to seal · A/D heater, W/S vent · Space on the green arc |
| Unpacking | Hold 1–4 for the latches, crosswise · hold Space to cut, W/S blade depth · Space to lift, A/D to keep level |
| Scanner | Mouse or WASD to aim · A/D frequency, W/S gain · 1/2/3 to confirm |
| Wiring | Drag wires to their colour, or W/S and Enter |

**Esc** leaves any task. Nothing is used up until it succeeds.

## Saving and checkpoints

| | |
|---|---|
| Automatic | Shortly after the shuttle leaves, then every 4 minutes while you're inside a pressurised module (not in disease stage 4). Also right before each wreck expedition |
| Manual | Any **MISSION LOG** terminal (Med-Bay, Storage & Comm) |
| Load | **CONTINUE** on the main menu, **LOAD LAST SAVE** in the pause menu, or the end-of-mission menu |
| What's saved | Your body, suit, inventory, every module and station, the story step, recovered logs, collected pickups |
| Where | `%LOCALAPPDATA%\MarsSurvival\Saved\` (delete it to reset everything) |

If you save while carrying a core or crate, it goes back into the rover.

---

← [Project Details](03-Project-Details.md) · Next: **[FAQ & Troubleshooting →](05-FAQ-and-Troubleshooting.md)**
