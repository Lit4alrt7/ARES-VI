# How to install and play ARES-VI

You don't need Unreal Engine or any developer tools to play the demo.

## System requirements

| | Minimum |
|---|---|
| OS | Windows 10 or 11, 64-bit |
| Graphics | DirectX 11 or 12 capable GPU |
| Disk space | About 1 GB free (exact sizes are on each release page) |
| Memory | 8 GB RAM |
| Input | Keyboard and mouse |

## Install

1. Download the game:
   - **Direct link:** [ARES-IV-Win64.zip](https://github.com/Lit4alrt7/ARES-VI/releases/latest/download/ARES-IV-Win64.zip) (always the newest version)
   - or open the **[Releases](https://github.com/Lit4alrt7/ARES-VI/releases/latest)** page and download **`ARES-IV-Win64.zip`** under **Assets**.
     Don't download "Source code". That's the project for developers, not the game.
2. Right-click the zip and choose **Extract All…**. Pick a normal folder, such as `Documents\Games`.
   Don't run the game from inside the zip. It won't find its files.
3. Open the extracted `ARES-IV` folder and double-click **`ARES-IV.exe`**.

`VERSION.txt` in the game folder shows which build you have.

### Check the download (optional)

Each release lists a SHA-256 checksum (also in `SHA256SUMS.txt` on the release page). In PowerShell, in your Downloads folder:

```powershell
Get-FileHash .\ARES-IV-Win64.zip -Algorithm SHA256
```

If the hash doesn't match, the download is damaged or isn't the official file. Download it again from the Releases page.

### Download by torrent (optional)

If the direct download is slow or keeps breaking, each release from v0.2.1 also has `ARES-IV-Win64.torrent` and `MAGNET.txt`. Open either one in a BitTorrent client (qBittorrent, Transmission, Deluge…). The torrent is web-seeded from the GitHub release, so it works even when nobody else is seeding. You get the same zip, so check it the same way.

### Updating

Download the new zip and extract it over the old folder (or into a new one). Saves and settings live outside the game folder, so they carry over.

### If Windows warns you

- **"Windows protected your PC" (SmartScreen):** the demo isn't code-signed. Click **More info → Run anyway**.
- **Missing DLL error (for example `VCRUNTIME140.dll`):** run the installer in `ARES-IV\Engine\Extras\Redist\en-us\` (`UEPrereqSetup_x64.exe`), then start the game again.
- **DirectX error on start:** update your graphics driver.

## First launch

- The game opens on the main menu. Choose **BEGIN NEW MISSION**.
- An archival briefing plays first. A short suit-training card then teaches the basics.
- Change keys, mouse sensitivity, FOV, audio and resolution under **SETTINGS & CONTROLS**.

## Basic controls

| Key | Action |
|---|---|
| W A S D / Mouse | Move / look |
| Space / Shift / C | Jump / sprint / crouch |
| E | Interact (hold for longer actions) |
| Left / Right mouse | Use tool or fire / secondary action |
| 1 – 4 | Pistol, weld gun, torque wrench, dosimeter |
| 5 / 6 | Drink / eat |
| H | Med-kit (tap to select, hold to inject) |
| Q | O2 canister |
| T | Talk to A.R.I.A. |
| G / N / U | Wrist computer / waypoints / minimal HUD |
| Esc | Pause menu |

The full list, including the rover controls, is in the [README](README.md#controls).

## Saves and settings

- The game saves automatically every few minutes while you're inside the station. You can also save at any **MISSION LOG** terminal.
- Saves and settings are stored in `%LOCALAPPDATA%\MarsSurvival\Saved\`. Delete that folder to reset everything.

## Uninstall

Delete the `ARES-IV` folder. To also remove saves and settings, delete `%LOCALAPPDATA%\MarsSurvival\`.

## Reporting a problem

Open an issue on the [Issues](https://github.com/Lit4alrt7/ARES-VI/issues/new/choose) page and pick **Bug report** or **Playtest feedback**. Include your game version from `VERSION.txt`, what you were doing, your Windows version and your graphics card. If the game crashed, zip the newest folder from `%LOCALAPPDATA%\MarsSurvival\Saved\Crashes\` and attach it.
