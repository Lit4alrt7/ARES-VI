# Security Policy

## Supported versions

Fixes go into the newest release only. If you're on an older build, update from the [Releases](https://github.com/Lit4alrt7/ARES-VI/releases) page.

| Version | Supported |
|---|---|
| Latest release (0.2.x) | Yes |
| Anything older | No |

## Reporting a vulnerability

**Please don't open a public issue.** Report it privately through GitHub:

**→ [Report a vulnerability](https://github.com/Lit4alrt7/ARES-VI/security/advisories/new)**

Include:

- what's affected: the release version, the file or script, or the commit,
- how to reproduce it,
- what someone could do with it.

The report stays private between you and the maintainer until a fix is out. Fixes ship as a new release, and the release notes credit you if you'd like that.

## Scope

**In scope**

- **Release archives.** Anything in `ARES-IV-Win64.zip` that shouldn't be there, or a published SHA-256 that doesn't match the file.
- **Scripts** in `Scripts/` (packaging, publishing, media capture, the A.R.I.A. online-mode setup): anything that could leak a credential or run code you didn't expect.
- **The optional online A.R.I.A. mode.** The player's API key is read from a Windows user environment variable at runtime and is never written to game files, saves or logs. Anything that breaks that is a vulnerability.
- **Secrets in the repository**, in any commit.

**Out of scope**

- Cheats or exploits inside the single-player game. Those are bugs; use the [bug report form](https://github.com/Lit4alrt7/ARES-VI/issues/new/choose).
- Problems in Unreal Engine itself. Report those to Epic Games.
- Copies of the game from anywhere other than this repository's Releases page.

## If you find a leaked key or token

Report it privately as above. The credential is revoked first and removed from the repository second.

More on how builds and releases are kept clean: [Documentation/Quality-and-Security.md](Documentation/Quality-and-Security.md).
