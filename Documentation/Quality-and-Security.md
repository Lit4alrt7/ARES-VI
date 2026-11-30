# Quality & Security

The standards ARES-VI is held to: what has to be true before code is merged and before a build is published. Reporting a vulnerability is covered in [SECURITY.md](../SECURITY.md).

## 1. Build hygiene

**Zero errors, no new warnings, both targets.**

| Target | When it must build |
|---|---|
| `MarsSurvivalEditor` Development, Win64 | Every change |
| `MarsSurvival` Shipping, Win64 | Every change that ships, and always before a release |

```bat
"<UE_5.3>\Engine\Build\BatchFiles\Build.bat" MarsSurvival Win64 Shipping -Project="<path>\MarsSurvival.uproject" -WaitMutex
```

- **Toolchain.** MSVC 14.44.35207 is pinned in the `*.Target.cs` files. UE 5.3 doesn't support the 14.5x toolset, so don't unpin it.
- **Warnings.** No new warnings in project code. Engine-header warnings (for example the UE 5.3 `FBoneMirrorInfo` deprecation, C4996) are known and don't count. Cook warnings about `FText` initialised from `FString` are localisation notices and don't affect the build.
- **Unity builds.** UnrealBuildTool merges several `.cpp` files into one translation unit, so a name at file scope can collide with a name in another file. A real example: a local `AlongY` in `MarsLadder.cpp` shadowed a file-scope `AlongY` from another file in the same unity blob (C4459, an error with the project's settings). Give file-scope helpers distinctive names and keep them in an anonymous namespace.
- **Adaptive non-unity.** Files you're editing are compiled on their own, so a unity collision can appear only after you commit. Do a clean Shipping build before tagging a release.

## 2. Code quality

- Conventions live in [CONTRIBUTING.md](../CONTRIBUTING.md): UE naming, units in names (`PressureKpa`, `DoseMsv`), simulation in game time through `MarsTime`, tuning values as commented `UPROPERTY(EditAnywhere)`.
- Gameplay is C++ only. No Blueprint logic.
- A.R.I.A. sees telemetry, never hidden state. Don't feed it hallucination intensity or story spoilers past the current step.
- New saved state must round-trip: save, quit, load, and check it.
- New story beats are reported with `UMarsNarrativeDirector::Report(...)`. If a step depends on an actor in the map, the map has to contain that actor (see the release checks below).

## 3. Testing before merge

1. Start a **new mission** and reach the system you changed.
2. If you touched saving, **save → quit → load**.
3. For visual changes, capture a still or a GIF (`Scripts/Capture-Media.ps1`) and attach it to the pull request.
4. For anything that ships, run `Scripts/Package-Windows.ps1` and launch the packaged `ARES-IV.exe` once.

## 4. Safe release packaging

Releases are built so that the download matches a commit anyone can inspect.

| Step | Why |
|---|---|
| Package from a **clean `git worktree`** of the pushed commit, not from a working copy | Uncommitted edits can't leak into a build, and a build can't break halfway because someone saved a file |
| `Package-Windows.ps1` writes `VERSION.txt` (version, commit, UTC build time) into the game folder | Bug reports name the exact build |
| It writes `SHA256SUMS.txt` and `release-info.json` next to the zip | Players and mirrors can verify the file |
| **Smoke test:** launch the packaged exe (for example with `-RenderOffScreen -nosound`) for about a minute, then check that no new folder appeared in `%LOCALAPPDATA%\MarsSurvival\Saved\Crashes\` | Catches missing content and startup crashes |
| **Content check:** every actor the story needs is in the saved map. The world generators run in the editor, so new sites only exist after the map is regenerated and saved | v0.2.0 shipped with wreck missions in code but no wreck sites in the map, and the story stopped at Sol 6 |
| Publish with `Publish-Release.ps1 -FullRelease` | `/releases/latest/download/...` skips pre-releases, so the README's download button would break |
| After publishing, **download through the public link** and compare the checksum | Proves the button works and the file is intact |
| Known issues go **in the release notes** | Players see them before they download |

Never upload a build nobody has launched.

## 5. Secrets

- **API keys never go in the repository**: not in `.ini` files, source, assets, scripts or release notes. A.R.I.A.'s optional online mode reads its key from the `ANTHROPIC_API_KEY` user environment variable at runtime.
- `.env` and `*.env` are ignored by Git.
- Publishing scripts take their GitHub token from the `GITHUB_TOKEN` environment variable or from Git's credential manager, and never print or save it.
- **GitHub secret scanning is on.** If it, or anyone, finds a secret: revoke it first, then remove it from the repository.

## 6. Repository security settings

| Setting | State | Notes |
|---|---|---|
| Security policy | On | [SECURITY.md](../SECURITY.md) in the repository root |
| Private vulnerability reporting | On | The "Report a vulnerability" button on the Security tab |
| Secret scanning alerts | On | |
| Security advisories | On | |
| Dependabot alerts | Not used | There are no package manifests to scan. Engine plugins ship with Unreal Engine |
| Code scanning | Not set up | CodeQL for C++ needs a full Unreal build, which hosted runners can't do in reasonable time. Revisit if a self-hosted runner is added |

## 7. Git hygiene

- `.uasset`, `.umap`, `.wav`, `.fbx` and `.glb` go through **Git LFS** (`.gitattributes`). Each saved version of `AresStation.umap` adds about 236 MB to LFS storage, so commit the map deliberately, not on every save.
- `Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/`, `Build/`, packaged output and `Release/` are ignored.
- Commit messages: a short imperative summary line, then details if needed.
- After a history rewrite, push with `--force-with-lease`, never a bare `--force`.
