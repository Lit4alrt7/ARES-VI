<#
.SYNOPSIS
    Builds, cooks and packages ARES-VI as a standalone Windows 64-bit game and zips it for a GitHub Release.

.DESCRIPTION
    Wraps Unreal Automation Tool (RunUAT BuildCookRun). Output:
        Release\<GameName>\<GameName>.exe   (+ engine/game content, prerequisites installer)
        Release\<GameName>-Win64.zip
    Nothing outside Release\ (and the usual Binaries\, Intermediate\, Saved\) is touched.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File Scripts\Package-Windows.ps1
    powershell -ExecutionPolicy Bypass -File Scripts\Package-Windows.ps1 -EngineDir "C:\Program Files\Epic Games\UE_5.3" -Configuration Development
#>
[CmdletBinding()]
param(
    # Unreal Engine 5.3 install folder (the one that contains Engine\).
    [string]$EngineDir = "",

    # Name of the release folder, the zip and the launcher .exe players double-click.
    [string]$GameName = "ARES-IV",

    # Shipping for releases; Development keeps the console and logs for testing.
    [ValidateSet("Shipping", "Development")]
    [string]$Configuration = "Shipping",

    # Optional folder for UE temp files and the shader cache (useful when drive C: is low on space).
    [string]$TempDir = "",

    # Version label written into VERSION.txt and release-info.json (default: YYYY.MM.DD-<commit>).
    [string]$Version = "",

    # Skip creating the zip.
    [switch]$NoZip
)

$ErrorActionPreference = "Stop"

$ProjectRoot = Split-Path -Parent $PSScriptRoot
$Project     = Join-Path $ProjectRoot "MarsSurvival.uproject"
$ReleaseDir  = Join-Path $ProjectRoot "Release"
$StagingDir  = Join-Path $ReleaseDir "_staging"
$GameDir     = Join-Path $ReleaseDir $GameName
# The zip name never changes between versions, so ".../releases/latest/download/<name>" stays a valid direct link.
$ZipPath     = Join-Path $ReleaseDir "$GameName-Win64.zip"
$SumsPath    = Join-Path $ReleaseDir "SHA256SUMS.txt"
$InfoPath    = Join-Path $ReleaseDir "release-info.json"
$Map         = "/Game/MarsSurvival/Maps/AresStation"

$Commit = ""
try { $Commit = (git -C $ProjectRoot rev-parse --short HEAD 2>$null) } catch { }
if (-not $Version) { $Version = (Get-Date -Format "yyyy.MM.dd") + $(if ($Commit) { "-$Commit" } else { "" }) }

function Fail($Message) { Write-Host "ERROR: $Message" -ForegroundColor Red; exit 1 }

# ---- Locate the engine -------------------------------------------------------
if (-not $EngineDir) {
    $candidates = @(
        "D:\Program Files\Epic Games\UE_5.3",
        "C:\Program Files\Epic Games\UE_5.3",
        "$env:ProgramFiles\Epic Games\UE_5.3"
    )
    $EngineDir = $candidates | Where-Object { Test-Path (Join-Path $_ "Engine\Build\BatchFiles\RunUAT.bat") } | Select-Object -First 1
}
if (-not $EngineDir) { Fail "Unreal Engine 5.3 not found. Pass -EngineDir `"<path to UE_5.3>`"." }
$RunUAT = Join-Path $EngineDir "Engine\Build\BatchFiles\RunUAT.bat"
if (-not (Test-Path $RunUAT)) { Fail "RunUAT.bat not found under $EngineDir." }
if (-not (Test-Path $Project)) { Fail "MarsSurvival.uproject not found at $Project." }

if ($TempDir) {
    New-Item -ItemType Directory -Force $TempDir | Out-Null
    $env:TEMP = $TempDir
    $env:TMP  = $TempDir
}

Write-Host "Engine:        $EngineDir"
Write-Host "Project:       $Project"
Write-Host "Configuration: $Configuration"
Write-Host "Output:        $GameDir"
Write-Host ""

# ---- Clean previous output (only inside Release\) ----------------------------
foreach ($path in @($StagingDir, $GameDir, $ZipPath, $SumsPath, $InfoPath)) {
    if (Test-Path $path) { Remove-Item -Recurse -Force $path }
}
New-Item -ItemType Directory -Force $ReleaseDir | Out-Null

# ---- Build, cook, stage, pak, archive ----------------------------------------
$uatArgs = @(
    "BuildCookRun",
    "-project=`"$Project`"",
    "-noP4",
    "-utf8output",
    "-platform=Win64",
    "-clientconfig=$Configuration",
    "-build",
    "-cook",
    "-map=$Map",
    "-stage",
    "-pak",
    "-prereqs",
    "-archive",
    "-archivedirectory=`"$StagingDir`"",
    "-unattended"
)
if ($Configuration -eq "Shipping") { $uatArgs += "-nodebuginfo" }

& $RunUAT @uatArgs
if ($LASTEXITCODE -ne 0) { Fail "BuildCookRun failed with exit code $LASTEXITCODE. See the log above." }

# ---- Rename the archive to the player-facing name ----------------------------
$archived = Join-Path $StagingDir "Windows"
if (-not (Test-Path $archived)) { Fail "Expected archive folder not found: $archived" }
Move-Item $archived $GameDir
Remove-Item -Recurse -Force $StagingDir

# The root .exe is a small bootstrap that launches MarsSurvival\Binaries\Win64\...; it can be renamed freely.
$bootstrap = Join-Path $GameDir "MarsSurvival.exe"
if (Test-Path $bootstrap) {
    Rename-Item $bootstrap "$GameName.exe"
} else {
    Write-Warning "MarsSurvival.exe not found in the archive; the launcher was not renamed."
}

# ---- Player-facing extras: version stamp and the install guide -----------------
$builtUtc = (Get-Date).ToUniversalTime().ToString("yyyy-MM-dd HH:mm 'UTC'")
@(
    "$GameName",
    "Version:       $Version",
    "Commit:        $Commit",
    "Built:         $builtUtc",
    "Configuration: $Configuration (Win64)",
    "",
    "Start the game with $GameName.exe. Setup and troubleshooting: INSTALL.md"
) | Set-Content -Path (Join-Path $GameDir "VERSION.txt") -Encoding UTF8
$installGuide = Join-Path $ProjectRoot "INSTALL.md"
if (Test-Path $installGuide) { Copy-Item $installGuide (Join-Path $GameDir "INSTALL.md") }

# ---- Zip, checksum, release info ---------------------------------------------
if (-not $NoZip) {
    Write-Host "Creating $ZipPath ..."
    Compress-Archive -Path $GameDir -DestinationPath $ZipPath -CompressionLevel Optimal

    $hash = (Get-FileHash -Algorithm SHA256 $ZipPath).Hash.ToLowerInvariant()
    $zipName = Split-Path -Leaf $ZipPath
    # sha256sum-compatible: "<hash>  <file>"
    "$hash  $zipName" | Set-Content -Path $SumsPath -Encoding ASCII

    $gameBytes = (Get-ChildItem $GameDir -Recurse -File | Measure-Object Length -Sum).Sum
    [ordered]@{
        game          = $GameName
        version       = $Version
        commit        = $Commit
        built_utc     = $builtUtc
        configuration = $Configuration
        zip           = $zipName
        zip_bytes     = (Get-Item $ZipPath).Length
        unpacked_bytes = $gameBytes
        sha256        = $hash
    } | ConvertTo-Json | Set-Content -Path $InfoPath -Encoding UTF8
}

Write-Host ""
Write-Host "Done." -ForegroundColor Green
Write-Host "  Version:     $Version"
Write-Host "  Game folder: $GameDir"
if (-not $NoZip) {
    $sizeMb = [math]::Round((Get-Item $ZipPath).Length / 1MB, 1)
    Write-Host "  Zip:         $ZipPath ($sizeMb MB)"
    Write-Host "  SHA-256:     $hash"
    Write-Host "  Checksums:   $SumsPath"
}
Write-Host "Play-test $GameName.exe, then publish with Scripts\Publish-Release.ps1."
