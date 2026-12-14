# FAQ & Troubleshooting

- [Questions](#questions)
- [Known issues](#known-issues)
- [Performance](#performance)
- [Fixes](#fixes)
- [Reporting a bug](#reporting-a-bug)

---

## Questions

### Do I need Unreal Engine?
No. The release zip is a standalone Windows build. Unreal Engine is only for people building from source.

### Why does Windows warn me when I start it?
The build isn't code-signed, so SmartScreen doesn't recognise it. Click **More info → Run anyway**. If you want to be sure the file is the official one, compare its SHA-256 with the release page ([how](04-Download-and-Controls.md#download)).

### The bunk won't let me sleep.
It refuses until the day's objectives are done. The exception is fatigue above 90 %. Check the objective card at the top right, or ask A.R.I.A. (**T**) "What should I do next?".

### Can I skip time?
The rest terminal in the crew quarters skips up to four hours at a time, with a short cooldown.

### I shot the creature and now an alarm is going off.
The round went through it and holed the pressure hull. Find the whistling breach with the red strobe and weld it shut with the weld gun (**2**, hold the left mouse button) before the module loses too much pressure. Shooting indoors is always a trade.

### How do I stop it coming?
Look after your body. The creature's pressure rises with untreated symptoms, missed medication, lack of sleep, bad air, radiation and panic. Scan yourself in the Med-Bay, take what the stage calls for, sleep, keep CO2 down. It never stops completely, but it comes less often.

### A vent hatch is stuck.
Hold **E** at the button panel next to it. Jams, fan faults and bent grilles each have a fix there, and the torque wrench makes it faster. Every panel has a twin on the other side.

### Where are my saves?
`%LOCALAPPDATA%\MarsSurvival\Saved\`. They survive updates. Delete that folder to start completely fresh.

### Does A.R.I.A. need the internet?
No. A local dialogue core answers by default, entirely on your PC. An optional online conversation mode exists for players who set up their own API key: [ARIA-Integration.md](https://github.com/Lit4alrt7/ARES-VI/blob/main/Documentation/ARIA-Integration.md).

### How long is the game?
Twelve Sols, designed for about eight hours, followed by free roam.

### Is the Caracas story in the game?
Not yet. It's the v0.3.0 story update; see [Lore & Story](01-Lore-and-Story.md). The current build tells the earlier version with Dr. David Miller. The keepsakes, the whispers and the creature's hunts in the wrecks that the update builds on are already in.

### Where can I see it before downloading?
The 37-second teaser is attached to every release from v0.2.1: [ARES-VI-Teaser.mp4](https://github.com/Lit4alrt7/ARES-VI/releases/latest/download/ARES-VI-Teaser.mp4). Depending on your browser it plays in a tab or downloads; any video player opens it. The [README](https://github.com/Lit4alrt7/ARES-VI#watch-it-move) has GIFs and clips from the same build.

## Known issues

### The story won't continue on Sol 6
**Fixed in v0.2.1.** In v0.2.0 the objective "Drive west to the KESTREL crash site" couldn't be completed, because that build's map was saved before the wreck sites were placed. Download the newest release; the wreck sites are in its map.

### Other notes
- **Full campaign not yet playtested end to end.** Pacing reports are very welcome, and so are notes from inside the MERIDIAN and TETHYS wrecks.
- **Saves from v0.2.0** load, but for the cleanest run start a new game: the station has new furniture (keepsakes in SEC-07 and the Med-Bay).
- **Release builds write no log files.** If something goes wrong, the crash folder (below) is what helps.

## Performance

| Lever | What it does |
|---|---|
| **Settings → Display → Render quality** (0–3) | The biggest single lever |
| Resolution, V-Sync, frame limit | Same tab |
| CCTV | The wall monitors only render within about 25 m of the camera bank, and the fullscreen monitor redraws at about 15 fps. Walking away frees that GPU time |
| Storms | Dust storms and solar storms thicken fog and volumetrics. If you only drop frames in storms, lower Render quality one step |
| First load | The station is assembled while the level loads, so the first load is the slowest |

Close browsers and other heavy programs if you see stutter.

## Fixes

| Problem | Fix |
|---|---|
| "VCRUNTIME140.dll was not found" or another missing DLL | Run `ARES-IV\Engine\Extras\Redist\en-us\UEPrereqSetup_x64.exe`, then start the game again |
| DirectX error on start | Update your graphics driver |
| Nothing happens when you double-click | Make sure you extracted the zip, not opened it. Run `ARES-IV.exe` from the extracted folder |
| The game is in the wrong window mode or resolution | Settings → Display. To reset everything, delete `%LOCALAPPDATA%\MarsSurvival\Saved\Config\` |
| Keys don't do what the docs say | You may have rebound them. Settings → Controls |
| Lost in the station | **N** shows the waypoint chevrons, **M** opens the tactical map, **T** and "What should I do next?" |

## Reporting a bug

[Open an issue](https://github.com/Lit4alrt7/ARES-VI/issues/new/choose) and pick **Bug report**, **Playtest feedback** or **Idea or balance**. Please include:

- the version from `VERSION.txt` in the game folder,
- what you were doing (Sol, time, module or site), what you expected, what happened,
- your Windows version and graphics card,
- after a crash: the newest folder from `%LOCALAPPDATA%\MarsSurvival\Saved\Crashes\`, zipped.

Security problems (for example, something in a release that shouldn't be there) go through [SECURITY.md](https://github.com/Lit4alrt7/ARES-VI/blob/main/SECURITY.md), not a public issue.

---

← [Download & Controls](04-Download-and-Controls.md) · [Home](Home.md)
