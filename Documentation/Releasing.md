# Releasing a Windows build

A handful of scripts cover the whole path from source to a download link:

| Step | Script | Output |
|---|---|---|
| 1. Package | `Scripts\Package-Windows.ps1` | `Release\ARES-IV\`, `ARES-IV-Win64.zip`, `SHA256SUMS.txt`, `release-info.json` |
| 2. Test | by hand, checklist below | |
| 3. Torrent | `Scripts\New-Torrent.ps1` | `ARES-IV-Win64.torrent` (web-seeded from the release) and `MAGNET.txt` |
| 4. Publish | `Scripts\Publish-Release.ps1` | A GitHub Release with the zip, checksum, torrent, magnet link and extra files, plus direct links |
| (media) | `Scripts\Capture-Media.ps1` | Fresh screenshots and GIFs in `Documentation\media\`, 24 fps clips in `Saved\MediaClips\` |
| (teaser) | `Scripts\Build-Trailer.ps1` | `gameplay-demo.gif`, `trailer-thumbnail.jpg` and `Release\ARES-VI-Teaser.mp4` |

Package from a clean `git worktree` of the pushed commit, so nothing uncommitted ends up in the build.

Other channels (mirrors, torrent) are covered in [Distribution.md](Distribution.md).

## 1. Package

From the project root:

```powershell
powershell -ExecutionPolicy Bypass -File Scripts\Package-Windows.ps1 -TempDir D:\Dev\Temp
```

Or double-click `Scripts\Package-Windows.bat`.

| Option | Default | Notes |
|---|---|---|
| `-EngineDir` | auto-detects `UE_5.3` under `D:\` or `C:\Program Files\Epic Games` | Folder that contains `Engine\` |
| `-GameName` | `ARES-IV` | Name of the folder, the zip and the launcher `.exe` |
| `-Configuration` | `Shipping` | Use `Development` for a test build with the console and logs |
| `-Version` | `YYYY.MM.DD-<commit>` | Written to `VERSION.txt` and `release-info.json` |
| `-TempDir` | *(system temp)* | Redirects UE temp files, for example to `D:\Dev\Temp` |
| `-NoZip` | off | Skip the zip, checksum and release info |

The script runs Unreal Automation Tool (`BuildCookRun`) with `-build -cook -stage -pak -prereqs -archive` for Win64, cooking only the `AresStation` map. It then renames the launcher to `ARES-IV.exe`, adds `VERSION.txt` and `INSTALL.md` to the game folder, zips it and writes the SHA-256 checksum.

```
Release/
├── ARES-IV/              the game (ARES-IV.exe, VERSION.txt, INSTALL.md, MarsSurvival/, Engine/)
├── ARES-IV-Win64.zip     upload this
├── SHA256SUMS.txt        "<sha256>  ARES-IV-Win64.zip"
└── release-info.json     version, commit, build time, sizes, hash
```

`Release/` is in `.gitignore`. Builds are never committed.

The cook prints a few dozen `LogText` warnings ("Saving FText … initialized from FString") for in-world sign text stored in `AresStation.umap`. They don't affect gameplay. Resaving the map, or building those texts with `FText::AsCultureInvariant`, would silence them.

Shipping builds write no log files. Use `-Configuration Development` when you need logs and the console.

## 2. Test checklist

Test the **zip**, not your working folder. Extract it somewhere new, ideally on a second PC without Unreal Engine:

- [ ] `ARES-IV.exe` starts, and the splash and main menu appear
- [ ] BEGIN NEW MISSION → briefing → suit training works
- [ ] Settings change and persist after restarting
- [ ] Save at a MISSION LOG terminal, quit, then CONTINUE
- [ ] Leave the station, board and drive the RV-1 rover, drill a core, dock and unload it
- [ ] Sleep is refused before the day's objectives are done, and works after
- [ ] Hallucinations and phantoms appear, shooting one leaves a hull breach, and the weld gun seals it (the `MarsSetStage` console command doesn't exist in Shipping builds, so test it in a Development build)
- [ ] No missing-DLL errors (if there are, ship the bundled `UEPrereqSetup_x64.exe`, which `-prereqs` already includes)

## 3. Torrent

```powershell
powershell -ExecutionPolicy Bypass -File Scripts\New-Torrent.ps1 -Tag v0.2.1
```

Run it on the final zip. Details: [Distribution.md](Distribution.md#3-torrent--magnet).

## 4. Publish on GitHub

```powershell
powershell -ExecutionPolicy Bypass -File Scripts\Publish-Release.ps1 -Tag v0.2.1 -Title "ARES-VI v0.2.1" -NotesFile Release\notes.md -FullRelease -ExtraAssets Release\ARES-VI-Teaser.mp4
```

| Option | Notes |
|---|---|
| `-Tag` | Required. Created on `-Target` (default `main`) if it doesn't exist yet |
| `-Title` | Release name. Default: `<game> <version>` |
| `-NotesFile` | Markdown file for the release notes. Default: generated download steps, version, commit and SHA-256 |
| `-FullRelease` | Publish as a normal release. Without it the release is a pre-release, which GitHub's `/releases/latest/...` links skip |
| `-Draft` | Create it as a draft you publish by hand |
| `-ExtraAssets` | More files to attach, for example the teaser video |

The script uploads `ARES-IV-Win64.zip` and `SHA256SUMS.txt`, plus `ARES-IV-Win64.torrent` and `MAGNET.txt` when they exist and anything passed with `-ExtraAssets`. It replaces older uploads with the same name, so you can rerun it after a rebuild. It authenticates with `GITHUB_TOKEN` if set, otherwise with the GitHub login Git already stores on this PC, and never prints the token.

The README's download button uses `https://github.com/Lit4alrt7/ARES-VI/releases/latest/download/ARES-IV-Win64.zip`, which always resolves to the newest full release.

GitHub release assets can be up to 2 GB each. They don't use Git LFS storage.

### Release notes template

For a hand-written `-NotesFile`:

```markdown
## ARES-VI — Playable Demo

Hard sci-fi psychological survival horror on Mars, 2087.

### Download
**[ARES-IV-Win64.zip](https://github.com/Lit4alrt7/ARES-VI/releases/download/<tag>/ARES-IV-Win64.zip)**
1. Extract it, then run **ARES-IV.exe**.
Full guide: [INSTALL.md](https://github.com/Lit4alrt7/ARES-VI/blob/main/INSTALL.md)

### Requirements
Windows 10/11 64-bit, DirectX 11/12 GPU, ~1 GB disk.

### Known issues
- The build is not code-signed. Windows SmartScreen will ask you to confirm.

SHA-256: `<hash from SHA256SUMS.txt>`
```
