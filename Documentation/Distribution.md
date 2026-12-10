# Distribution

How the playable build gets from this PC to players. GitHub Releases is the primary channel. Everything else is optional and only worth doing once a release exists there.

## 1. GitHub Releases (primary)

```powershell
powershell -ExecutionPolicy Bypass -File Scripts\Package-Windows.ps1 -Version 0.2.1
powershell -ExecutionPolicy Bypass -File Scripts\New-Torrent.ps1 -Tag v0.2.1
powershell -ExecutionPolicy Bypass -File Scripts\Publish-Release.ps1 -Tag v0.2.1 -Title "ARES-VI v0.2.1" -NotesFile Release\notes.md -FullRelease -ExtraAssets Release\ARES-VI-Teaser.mp4
```

`Package-Windows.ps1` writes into `Release\` (git-ignored):

| File | What it is |
|---|---|
| `ARES-IV\` | The game folder: `ARES-IV.exe`, `VERSION.txt`, `INSTALL.md`, engine and game content |
| `ARES-IV-Win64.zip` | What players download. The name never changes between versions |
| `SHA256SUMS.txt` | `sha256sum`-format checksum of the zip |
| `release-info.json` | Version, commit, build time, sizes and hash (read by `Publish-Release.ps1`) |

`Publish-Release.ps1` creates or updates the release for the tag and uploads the zip and the checksum file. It replaces older uploads with the same name, so you can rerun it after fixing a build. It authenticates with `GITHUB_TOKEN` if set, otherwise with the GitHub login Git already stores on this PC.

### Direct links

| Link | Points to |
|---|---|
| `https://github.com/Lit4alrt7/ARES-VI/releases/latest/download/ARES-IV-Win64.zip` | The newest **full** release. This is the link in the README. Pre-releases are skipped, so publish with `-FullRelease` |
| `https://github.com/Lit4alrt7/ARES-VI/releases/download/<tag>/ARES-IV-Win64.zip` | One specific version, forever |
| `https://github.com/Lit4alrt7/ARES-VI/releases/latest` | The release page with notes and all files |

Each GitHub release asset can be up to 2 GB. Release downloads don't count against Git LFS storage or bandwidth.

## 2. Mirrors (optional)

Use a mirror if GitHub is slow or blocked for some players. Upload the **same zip** and keep `SHA256SUMS.txt` next to it, so players can check that the mirror copy matches.

- **itch.io** (recommended for games): create a project, upload the zip as a Windows download. The `butler` CLI can push updates (`butler push Release\ARES-IV itch-user/ares-vi:windows`).
- **Google Drive / OneDrive / Dropbox:** upload the zip and share it as "anyone with the link". These links show a confirmation page for large files, so they aren't true direct links.

Add mirror links to the release notes and the README's Download section only after you have downloaded and tested them yourself.

## 3. Torrent / magnet

Every release from v0.2.1 ships a torrent next to the zip. It is **web-seeded**: the torrent names the version's GitHub download as a source, so a client can download it even when no peer is online. Peers who seed make it faster and keep it alive if GitHub is unreachable.

```powershell
powershell -ExecutionPolicy Bypass -File Scripts\New-Torrent.ps1 -Tag v0.2.1
```

| File | What it is |
|---|---|
| `Release\ARES-IV-Win64.torrent` | Single-file BitTorrent v1 torrent of the zip, with public trackers and the web seed `https://github.com/Lit4alrt7/ARES-VI/releases/download/<tag>/ARES-IV-Win64.zip` |
| `Release\MAGNET.txt` | The magnet link (with the web seed and trackers in it), the info hash and the zip's SHA-256 |

`Publish-Release.ps1` attaches both automatically when they exist. Run `New-Torrent.ps1` on the **final** zip: the torrent's piece hashes are tied to that exact file, so a rebuilt zip needs a new torrent.

The web seed uses the version-specific link, never `/latest/`, because the latest zip changes with every release and would no longer match the hashes. Clients that support web seeds include qBittorrent, Transmission, Deluge and BiglyBT. To seed yourself, open the `.torrent` in your client and point it at the folder that already holds the zip; it checks the file and starts seeding.

## 4. Verifying a download

Players (or you, before announcing) can check a zip against the published checksum:

```powershell
Get-FileHash .\ARES-IV-Win64.zip -Algorithm SHA256
```

The hash must match the one in `SHA256SUMS.txt` and in the release notes.

## 5. Before you announce a release

- [ ] Play the zip from a fresh folder (see the checklist in [Releasing.md](Releasing.md))
- [ ] The README's download button resolves (open it in a private browser window)
- [ ] The checksum in the release notes matches the uploaded file
- [ ] Known issues for this build are listed in the release notes
