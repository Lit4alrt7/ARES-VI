<#
.SYNOPSIS
    Publishes the packaged build (Release\) as a GitHub Release with direct download links.

.DESCRIPTION
    Run Scripts\Package-Windows.ps1 first. This script:
      1. reads Release\release-info.json,
      2. creates (or updates) the GitHub Release for -Tag on the current commit of main,
      3. uploads ARES-IV-Win64.zip and SHA256SUMS.txt (replacing older copies with the same name),
      4. prints the permanent direct download links.

    Authentication: the GITHUB_TOKEN environment variable if set, otherwise the GitHub credential
    Git already stores on this PC (Git Credential Manager). The token is never printed or saved.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File Scripts\Publish-Release.ps1 -Tag v0.2.0-demo -Title "ARES-VI Playable Demo v0.2.0"
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)] [string]$Tag,
    [string]$Title = "",
    [string]$NotesFile = "",
    [string]$Target = "main",
    [switch]$Draft,
    [switch]$FullRelease,  # default is a pre-release (demo)
    # More files to attach, for example a trailer video. Release\<zip name>.torrent and MAGNET.txt
    # (from New-Torrent.ps1) are attached automatically when they exist.
    [string[]]$ExtraAssets = @()
)

$ErrorActionPreference = "Stop"
$ProjectRoot = Split-Path -Parent $PSScriptRoot
$ReleaseDir  = Join-Path $ProjectRoot "Release"
$InfoPath    = Join-Path $ReleaseDir "release-info.json"
$SumsPath    = Join-Path $ReleaseDir "SHA256SUMS.txt"

if (-not (Test-Path $InfoPath)) { throw "Release\release-info.json not found. Run Scripts\Package-Windows.ps1 first." }
$info    = Get-Content $InfoPath -Raw | ConvertFrom-Json
$ZipPath = Join-Path $ReleaseDir $info.zip
if (-not (Test-Path $ZipPath)) { throw "$($info.zip) not found in Release\." }

# ---- Repository from the origin remote ------------------------------------------
$remote = git -C $ProjectRoot remote get-url origin
if ($remote -notmatch 'github\.com[:/](?<owner>[^/]+)/(?<repo>[^/.]+?)(\.git)?$') { throw "origin is not a GitHub URL: $remote" }
$Owner = $Matches.owner; $Repo = $Matches.repo

# ---- Token ---------------------------------------------------------------------
function Get-StoredGitHubToken {
    # Ask Git's credential helper directly. Windows PowerShell would prefix piped input with a
    # byte-order mark that git rejects, so write to the process's stdin with a BOM-less encoding.
    $previous = [Console]::InputEncoding
    [Console]::InputEncoding = New-Object System.Text.UTF8Encoding($false)
    try {
        $psi = New-Object System.Diagnostics.ProcessStartInfo
        $psi.FileName = "git"
        $psi.Arguments = "-c credential.interactive=never credential fill"
        $psi.UseShellExecute = $false
        $psi.RedirectStandardInput = $true
        $psi.RedirectStandardOutput = $true
        $psi.RedirectStandardError = $true
        $psi.EnvironmentVariables["GIT_TERMINAL_PROMPT"] = "0"
        $p = [System.Diagnostics.Process]::Start($psi)
        $p.StandardInput.Write("protocol=https`nhost=github.com`n`n")
        $p.StandardInput.Close()
        $out = $p.StandardOutput.ReadToEnd()
        $p.WaitForExit()
    } finally {
        [Console]::InputEncoding = $previous
    }
    foreach ($line in ($out -split "`n")) {
        if ($line -like "password=*") { return $line.Substring(9).Trim() }
    }
    return ""
}

$Token = $env:GITHUB_TOKEN
if (-not $Token) { $Token = Get-StoredGitHubToken }
if (-not $Token) { throw "No GitHub token. Set GITHUB_TOKEN (repo scope) or push once with Git so the credential is stored." }

$Headers = @{
    Authorization          = "Bearer $Token"
    Accept                 = "application/vnd.github+json"
    "X-GitHub-Api-Version" = "2022-11-28"
    "User-Agent"           = "release-script"
}
$Api = "https://api.github.com/repos/$Owner/$Repo"

# ---- Notes ---------------------------------------------------------------------
if (-not $Title) { $Title = "$($info.game) $($info.version)" }
$sizeMb = [math]::Round($info.zip_bytes / 1MB, 0)
if ($NotesFile) {
    # A plain string: Get-Content would attach PS* note properties that ConvertTo-Json serializes too.
    $Body = [System.IO.File]::ReadAllText((Resolve-Path $NotesFile).Path, [System.Text.Encoding]::UTF8)
} else {
    $Body = @"
## Download

**[$($info.zip)](https://github.com/$Owner/$Repo/releases/download/$Tag/$($info.zip))** ($sizeMb MB, Windows 10/11 64-bit)

1. Download the zip and extract it (right-click, then Extract All).
2. Open the extracted folder and run **$($info.game).exe**.

Full guide: [INSTALL.md](https://github.com/$Owner/$Repo/blob/main/INSTALL.md)

## Build

| | |
|---|---|
| Version | $($info.version) |
| Commit | $($info.commit) |
| Built | $($info.built_utc) |
| SHA-256 | ``$($info.sha256)`` |

Verify in PowerShell: ``Get-FileHash .\$($info.zip) -Algorithm SHA256``
"@
}

# ---- Create or reuse the release -------------------------------------------------
$release = $null
try { $release = Invoke-RestMethod -Headers $Headers -Uri "$Api/releases/tags/$Tag" -Method Get } catch { $release = $null }

$payload = @{
    tag_name         = $Tag
    target_commitish = $Target
    name             = $Title
    body             = $Body
    draft            = [bool]$Draft
    prerelease       = -not $FullRelease
} | ConvertTo-Json
# Windows PowerShell sends string bodies as ISO-8859-1; send UTF-8 bytes so notes keep their symbols.
$payloadBytes = [System.Text.Encoding]::UTF8.GetBytes($payload)
$json = "application/json; charset=utf-8"

if ($release) {
    Write-Host "Updating existing release $Tag ..."
    $release = Invoke-RestMethod -Headers $Headers -Uri "$Api/releases/$($release.id)" -Method Patch -Body $payloadBytes -ContentType $json
} else {
    Write-Host "Creating release $Tag on $Target ..."
    $release = Invoke-RestMethod -Headers $Headers -Uri "$Api/releases" -Method Post -Body $payloadBytes -ContentType $json
}

# ---- Upload assets ---------------------------------------------------------------
$TorrentPath = Join-Path $ReleaseDir ([IO.Path]::ChangeExtension($info.zip, ".torrent"))
$MagnetPath  = Join-Path $ReleaseDir "MAGNET.txt"
$assets = @($ZipPath, $SumsPath, $TorrentPath, $MagnetPath) + @($ExtraAssets | ForEach-Object { (Resolve-Path $_).Path })
foreach ($file in $assets) {
    if (-not (Test-Path $file)) { continue }
    $name = Split-Path -Leaf $file
    foreach ($old in @($release.assets | Where-Object { $_.name -eq $name })) {
        Invoke-RestMethod -Headers $Headers -Uri "$Api/releases/assets/$($old.id)" -Method Delete | Out-Null
    }
    $type = switch -Wildcard ($name) {
        "*.zip"     { "application/zip" }
        "*.torrent" { "application/x-bittorrent" }
        "*.mp4"     { "video/mp4" }
        "*.jpg"     { "image/jpeg" }
        "*.png"     { "image/png" }
        "*.json"    { "application/json" }
        default     { "text/plain" }
    }
    $mb = [math]::Round((Get-Item $file).Length / 1MB, 1)
    Write-Host "Uploading $name ($mb MB) ..."
    $uploadUri = "https://uploads.github.com/repos/$Owner/$Repo/releases/$($release.id)/assets?name=$([uri]::EscapeDataString($name))"
    Invoke-RestMethod -Headers $Headers -Uri $uploadUri -Method Post -InFile $file -ContentType $type -TimeoutSec 3600 | Out-Null
}

Write-Host ""
Write-Host "Published: $($release.html_url)" -ForegroundColor Green
Write-Host "Direct download (this version): https://github.com/$Owner/$Repo/releases/download/$Tag/$($info.zip)"
Write-Host "Direct download (always latest): https://github.com/$Owner/$Repo/releases/latest/download/$($info.zip)"
if (-not $FullRelease) { Write-Host "Note: pre-releases are skipped by /releases/latest. Publish with -FullRelease for the 'latest' link to work." }
