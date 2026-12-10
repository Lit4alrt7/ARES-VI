<#
.SYNOPSIS
    Captures README screenshots and short gameplay GIFs from the running game, unattended.

.DESCRIPTION
    Each scene starts the game off-screen (no window, no sound) with the project's dev capture flags
    (-AutoShot, -DevCmd..., -AutoBoard, -AutoDrive ...), waits for the last AutoShot in the log,
    closes the game and copies the new PNGs into Documentation/media/<scene>-NN.png.
    Scenes with a GIF also get Documentation/media/<scene>.gif, built with ffmpeg (palette-optimised).

    Requires a compiled Development Editor target (the game runs as UnrealEditor.exe -game).

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File Scripts\Capture-Media.ps1
    powershell -ExecutionPolicy Bypass -File Scripts\Capture-Media.ps1 -Scenes rover,cctv
#>
[CmdletBinding()]
param(
    [string[]]$Scenes = @(),
    [string]$EngineDir = "",
    [string]$FFmpeg = "",
    [int]$Width = 1280,
    [int]$Height = 720,
    [int]$GifWidth = 640,
    [int]$TimeoutSeconds = 240,
    [switch]$KeepFrames
)

$ErrorActionPreference = "Stop"
$ProjectRoot = Split-Path -Parent $PSScriptRoot
$Project     = Join-Path $ProjectRoot "MarsSurvival.uproject"
$MediaDir    = Join-Path $ProjectRoot "Documentation\media"
$ShotsRoot   = Join-Path $ProjectRoot "Saved\Screenshots"
$LogFile     = Join-Path $ProjectRoot "Saved\Logs\MarsSurvival.log"
$Map         = "/Game/MarsSurvival/Maps/AresStation"

function Range([double]$From, [double]$To, [double]$Step) {
    $t = @(); for ($x = $From; $x -le $To + 1e-6; $x += $Step) { $t += [math]::Round($x, 2) }; return $t
}

# ---- Scenes --------------------------------------------------------------------
# Args: extra command-line flags. Shots: AutoShot times (s after play starts). Gif: frames to animate (all shots).
# Console commands go through -DevCmd (underscores become spaces, "|" separates commands).
$Catalog = [ordered]@{
    "rover-drive" = @{
        Args  = @("-EvaUnlocked", "-DevCmdAt=1", "-DevCmd=MarsSkipTutorial", "-AutoBoard", "-AutoDrive")
        Shots = Range 7 12.6 0.2
        Gif   = $true
        Fps   = 5
    }
    "rover-cab" = @{
        Args  = @("-EvaUnlocked", "-DevCmdAt=1", "-DevCmd=MarsSkipTutorial", "-AutoBoard", "-AutoDrive", "-AutoCab")
        Shots = @(16)
    }
    "rover-drill" = @{
        # Site tag without "_" (DevCmd turns underscores into spaces).
        Args  = @("-EvaUnlocked", "-DevCmdAt=1", "-DevCmd=MarsSkipTutorial|MarsRoverTo_CRATER", "-AutoBoard", "-AutoTool")
        Shots = Range 8 16 0.25
        Gif   = $true
        Fps   = 4
    }
    "cctv" = @{
        Args  = @("-DevCmdAt=6", "-DevCmd=MarsSkipTutorial|MarsSetStage_3", "-DevCmd2At=9", "-DevCmd2=MarsCctv_3|MarsFeedGhost_2|MarsFeedGhost_3")
        Shots = @(10, 11, 12, 13)
    }
    "observation-deck" = @{
        Args  = @("-DevCmdAt=6", "-DevCmd=MarsSkipTutorial|MarsDoffSuit|MarsSetHour_14", "-DevCmd2At=8", "-DevCmd2=MarsGoTo_Observation_0_0_0_-5")
        Shots = @(11)
    }
    "minigame-synthesis" = @{
        Args  = @("-DevCmdAt=6", "-DevCmd=MarsSkipTutorial|MarsDoffSuit", "-DevCmd2At=8", "-DevCmd2=MarsMinigame_2")
        Shots = @(11)
    }
    "rover-orbit" = @{
        # RV-1 docked at the vehicle bay; -AutoLookAround orbits the chase camera 30 deg/s.
        Args  = @("-EvaUnlocked", "-DevCmdAt=1", "-DevCmd=MarsSkipTutorial|MarsSetHour_16", "-AutoBoard", "-AutoLookAround")
        Shots = Range 6 18 0.4
        Gif   = $true
        Fps   = 6
    }
    "rover-bay" = @{
        # Stills around the bay; frame 01 (station domes behind the rover) is the README banner source.
        Args  = @("-EvaUnlocked", "-DevCmdAt=1", "-DevCmd=MarsSkipTutorial|MarsSetHour_17", "-AutoBoard", "-AutoLookAround")
        Shots = Range 6 17 1
    }
    # Wreck sites: MarsRoverTo turns "-" back into "_", so WRECK-KESTREL is the WRECK_KESTREL site.
    "wreck-kestrel" = @{
        Args  = @("-EvaUnlocked", "-DevCmdAt=1", "-DevCmd=MarsSkipTutorial|MarsSetHour_15|MarsRoverTo_WRECK-KESTREL_1400", "-AutoBoard", "-AutoLookAround")
        Shots = @(13.5, 14.5, 15.5)
    }
    "keepsakes" = @{
        # Mom's letter on the footlocker and June's drawing above the bunk (SEC-07), read; the clipboard in the Med-Bay.
        Args  = @("-DevCmdAt=5", "-DevCmd=MarsSkipTutorial|MarsDoffSuit",
                  "-DevCmd2At=7", "-DevCmd2=MarsLookAt_MarsKeepsake_1_80", "-DevCmd3At=8", "-DevCmd3=MarsUse_0.1",
                  "-DevCmd4At=11", "-DevCmd4=MarsLookAt_MarsKeepsake_2_95", "-DevCmd5At=12", "-DevCmd5=MarsUse_0.1",
                  "-DevCmd6At=15", "-DevCmd6=MarsLookAt_MarsKeepsake_0_120")
        Shots = @(9.5, 13.5, 16.5)
    }
    "mission-log" = @{
        Args  = @("-AutoMissionLog", "-DevCmdAt=4", "-DevCmd=MarsStoryStep_44",
                  "-DevCmd2At=6", "-DevCmd2=MarsLookAt_MarsKeepsake_1_80", "-DevCmd3At=7", "-DevCmd3=MarsUse_0.1",
                  "-DevCmd4At=10", "-DevCmd4=MarsPause")
        Shots = @(12)
    }

    # ---- Clips: every frame at a fixed 24 fps of game time (smooth video for the demo GIF and the teaser) ----
    # Clip = @(start seconds, length seconds). Frames -> Saved\MediaClips\<scene>\, video -> Saved\MediaClips\<scene>.mp4.
    "clip-rover" = @{
        Args = @("-EvaUnlocked", "-DevCmdAt=1", "-DevCmd=MarsSkipTutorial|MarsSetHour_16", "-AutoBoard", "-AutoDrive")
        Clip = @(7, 6)
    }
    "clip-wreck" = @{
        Args = @("-EvaUnlocked", "-DevCmdAt=1", "-DevCmd=MarsSkipTutorial|MarsSetHour_15|MarsRoverTo_WRECK-KESTREL_1400", "-AutoBoard", "-AutoLookAround")
        Clip = @(11.5, 6)
    }
    "clip-station" = @{
        # Walking the Bio-Dome like a player: head bob, footsteps, the racks going past.
        Args = @("-DevCmdAt=4", "-DevCmd=MarsSkipTutorial|MarsDoffSuit",
                 "-DevCmd2At=5", "-DevCmd2=MarsGoTo_BIO-DOME_-300_0_0_-4|MarsRoute_BIO-DOME_-300,0/300,0")
        Clip = @(6, 6)
    }
    "clip-watering" = @{
        Args = @("-DevCmdAt=6", "-DevCmd=MarsSkipTutorial|MarsDoffSuit", "-DevCmd2At=8", "-DevCmd2=MarsMinigame_0", "-AutoMinigame")
        Clip = @(9, 5)
    }
    "clip-cctv" = @{
        Args = @("-DevCmdAt=6", "-DevCmd=MarsSkipTutorial|MarsSetStage_3", "-DevCmd2At=8", "-DevCmd2=MarsCctv_1",
                 "-DevCmd3At=9.5", "-DevCmd3=MarsCctv_3|MarsFeedGhost_3", "-DevCmd4At=11", "-DevCmd4=MarsCctv_5")
        Clip = @(8.4, 4.6)
    }
    "clip-creature" = @{
        # Night in the crew quarters; a phantom is projected ahead and comes for you.
        Args = @("-DevCmdAt=4", "-DevCmd=MarsSkipTutorial|MarsDoffSuit|MarsSetHour_23|MarsSetStage_3",
                 "-DevCmd2At=5", "-DevCmd2=MarsGoTo_CREW_-150_0_0_-3", "-DevCmd3At=6.5", "-DevCmd3=MarsSpawnPhantom")
        Clip = @(6, 5)
    }

    "minigame-watering" = @{
        Args  = @("-DevCmdAt=6", "-DevCmd=MarsSkipTutorial|MarsDoffSuit", "-DevCmd2At=8", "-DevCmd2=MarsMinigame_0", "-AutoMinigame")
        Shots = Range 10 14 0.25
        Gif   = $true
        Fps   = 4
    }
}

# "-File ... -Scenes a,b" arrives as one string; accept both forms.
$Scenes = @($Scenes | ForEach-Object { $_ -split ',' } | ForEach-Object { $_.Trim() } | Where-Object { $_ })
if ($Scenes.Count -eq 0) { $Scenes = @($Catalog.Keys) }

# ---- Tools ---------------------------------------------------------------------
if (-not $EngineDir) {
    $EngineDir = @("D:\Program Files\Epic Games\UE_5.3", "C:\Program Files\Epic Games\UE_5.3") |
        Where-Object { Test-Path (Join-Path $_ "Engine\Binaries\Win64\UnrealEditor.exe") } | Select-Object -First 1
}
$Editor = Join-Path $EngineDir "Engine\Binaries\Win64\UnrealEditor.exe"
if (-not (Test-Path $Editor)) { throw "UnrealEditor.exe not found. Pass -EngineDir." }

if (-not $FFmpeg) {
    $cmd = Get-Command ffmpeg -ErrorAction SilentlyContinue
    if ($cmd) { $FFmpeg = $cmd.Source }
    else {
        $FFmpeg = Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages" -Recurse -Filter ffmpeg.exe -ErrorAction SilentlyContinue |
            Select-Object -First 1 -ExpandProperty FullName
    }
}

New-Item -ItemType Directory -Force $MediaDir | Out-Null

$ClipRoot = Join-Path $ProjectRoot "Saved\MediaClips"
# The engine writes clip frames to Screenshots\<platform>\Clip (WindowsEditor here).

foreach ($name in $Scenes) {
    if (-not $Catalog.Contains($name)) { Write-Warning "Unknown scene '$name' - skipped"; continue }
    $scene = $Catalog[$name]
    $isClip = $null -ne $scene.Clip
    $shots = @($scene.Shots)

    $start = Get-Date
    $argsList = @("`"$Project`"", $Map, "-game", "-RenderOffScreen", "-nosound", "-windowed",
                  "-ResX=$Width", "-ResY=$Height", "-NoBriefing", "-NoHintSave", "-log")
    if ($isClip) {
        # Fixed time step: every rendered frame is exactly 1/24 s of game time.
        Write-Host "=== $name (clip: $($scene.Clip[1]) s at 24 fps)"
        Get-ChildItem $ShotsRoot -Directory -Recurse -Filter "Clip" -ErrorAction SilentlyContinue | Remove-Item -Recurse -Force
        $argsList += @("-AutoClip=$($scene.Clip[0]),$($scene.Clip[1])", "-BENCHMARK", "-FPS=24", "-UseFixedTimeStep")
        $donePattern = "AutoClip done"
    } else {
        Write-Host "=== $name ($($shots.Count) frame(s))"
        $argsList += "-AutoShot=$($shots -join ',')"
        $donePattern = "AutoShot $($shots.Count - 1) at"
    }
    $argsList += $scene.Args
    $proc = Start-Process -FilePath $Editor -ArgumentList $argsList -PassThru

    # Wait for the last frame's log line, then give the PNG a moment to hit the disk.
    $deadline = $start.AddSeconds($TimeoutSeconds)
    $done = $false
    while ((Get-Date) -lt $deadline -and -not $proc.HasExited) {
        Start-Sleep -Seconds 2
        if ((Test-Path $LogFile) -and (Get-Item $LogFile).LastWriteTime -gt $start) {
            if (Select-String -Path $LogFile -Pattern $donePattern -SimpleMatch -Quiet) { $done = $true; break }
        }
    }
    Start-Sleep -Seconds 3
    if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force }
    if (-not $done) { Write-Warning "$name timed out before the last frame." }

    if ($isClip) {
        $frames = @(Get-ChildItem $ShotsRoot -Recurse -Filter "frame_*.png" -ErrorAction SilentlyContinue |
            Where-Object { $_.Directory.Name -eq "Clip" } | Sort-Object Name)
        if ($frames.Count -lt 2) { Write-Warning "$name produced no clip frames."; continue }
        $dir = Join-Path $ClipRoot $name
        if (Test-Path $dir) { Remove-Item $dir -Recurse -Force }
        New-Item -ItemType Directory -Force $dir | Out-Null
        $i = 0
        foreach ($f in $frames) { Move-Item $f.FullName (Join-Path $dir ("f{0:D5}.png" -f $i)); $i++ }
        Write-Host "  $($frames.Count) frame(s) -> Saved\MediaClips\$name\"
        if ($FFmpeg) {
            $mp4 = Join-Path $ClipRoot "$name.mp4"
            & $FFmpeg -y -loglevel error -framerate 24 -i (Join-Path $dir "f%05d.png") -c:v libx264 -preset slow -crf 18 -pix_fmt yuv420p -movflags +faststart $mp4
            $still = Join-Path $ClipRoot "$name.jpg"
            & $FFmpeg -y -loglevel error -i (Join-Path $dir ("f{0:D5}.png" -f [int]($frames.Count * 0.6))) -q:v 3 $still
            if (Test-Path $mp4) { Write-Host ("  Video -> Saved\MediaClips\{0}.mp4 ({1:N1} MB)" -f $name, ((Get-Item $mp4).Length / 1MB)) }
        }
        continue
    }

    $frames = Get-ChildItem $ShotsRoot -Recurse -Filter *.png -ErrorAction SilentlyContinue |
        Where-Object { $_.LastWriteTime -gt $start } | Sort-Object LastWriteTime
    if ($frames.Count -eq 0) { Write-Warning "$name produced no frames."; continue }

    $i = 0
    foreach ($f in $frames) {
        $dest = Join-Path $MediaDir ("{0}-{1:D2}.png" -f $name, $i)
        Copy-Item $f.FullName $dest -Force
        $i++
    }
    Write-Host "  $($frames.Count) frame(s) -> Documentation\media\$name-NN.png"

    if ($scene.Gif -and $FFmpeg -and $frames.Count -gt 1) {
        $gif = Join-Path $MediaDir "$name.gif"
        $fps = if ($scene.Fps) { $scene.Fps } else { 5 }
        $pattern = Join-Path $MediaDir "$name-%02d.png"
        $filter = "fps=$fps,scale=${GifWidth}:-1:flags=lanczos,split[a][b];[a]palettegen=max_colors=128:stats_mode=diff[p];[b][p]paletteuse=dither=bayer:bayer_scale=4"
        & $FFmpeg -y -loglevel error -framerate $fps -i $pattern -filter_complex $filter -loop 0 $gif
        if (Test-Path $gif) {
            Write-Host ("  GIF -> Documentation\media\{0}.gif ({1:N1} MB)" -f $name, ((Get-Item $gif).Length / 1MB))
            if (-not $KeepFrames) {
                Get-ChildItem $MediaDir -Filter "$name-*.png" | Where-Object { $_.Name -ne "$name-00.png" } | Remove-Item
            }
        }
    }
}
Write-Host "Done. Review Documentation\media before committing."
