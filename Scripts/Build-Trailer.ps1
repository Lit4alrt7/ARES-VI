<#
.SYNOPSIS
    Cuts the README gameplay GIF, the trailer thumbnail and the teaser video from captured gameplay clips.

.DESCRIPTION
    Input: the 24 fps clips that Capture-Media.ps1 records into Saved\MediaClips\clip-*.mp4:

        powershell -ExecutionPolicy Bypass -File Scripts\Capture-Media.ps1 -Scenes clip-rover,clip-station,clip-watering,clip-cctv,clip-wreck,clip-creature

    Output:
        Documentation\media\gameplay-demo.gif      ~14 s loop for the README (rover, station, tasks, CCTV, wreck, creature)
        Documentation\media\trailer-thumbnail.jpg  image for the README's trailer slot
        Release\ARES-VI-Teaser.mp4                 ~35 s teaser with title cards (attach it to the GitHub release)

    Everything is generated: the footage comes from the game, the title cards are drawn by ffmpeg and the
    soundtrack is a wind-and-drone bed synthesized by ffmpeg's own audio sources. No music or sound files are used.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File Scripts\Build-Trailer.ps1
    powershell -ExecutionPolicy Bypass -File Scripts\Build-Trailer.ps1 -GifWidth 480 -GifFps 10 -Silent
#>
[CmdletBinding()]
param(
    [string]$FFmpeg = "",
    [string]$Font = "C:\Windows\Fonts\consola.ttf",
    [int]$GifWidth = 560,
    [int]$GifFps = 12,
    [string]$Url = "github.com/Lit4alrt7/ARES-VI",
    [switch]$Silent
)

$ErrorActionPreference = "Stop"
$ProjectRoot = Split-Path -Parent $PSScriptRoot
$ClipRoot    = Join-Path $ProjectRoot "Saved\MediaClips"
$MediaDir    = Join-Path $ProjectRoot "Documentation\media"
$ReleaseDir  = Join-Path $ProjectRoot "Release"
$Work        = Join-Path $ClipRoot "_cut"

# ---- Edit lists ------------------------------------------------------------------
# Clip: @{ Clip = scene; From = seconds into the clip; Len = seconds }. Card: @{ Title; Sub; Len }.
$Teaser = @(
    @{ Title = "MARS, 2087";                     Sub = "ARES-IV FORWARD OUTPOST, ARABIA TERRA"; Len = 2.8 }
    @{ Clip = "clip-rover";    From = 0.0; Len = 3.6 }
    @{ Title = "THE CREW WAS EVACUATED";         Sub = "ONE OF THEM WAS ASKED TO STAY";         Len = 2.8 }
    @{ Clip = "clip-station";  From = 0.2; Len = 3.4 }
    @{ Clip = "clip-watering"; From = 0.4; Len = 2.6 }
    @{ Title = "KEEP THE STATION ALIVE";         Sub = "THEN DRIVE OUT TO WHAT FELL FROM ORBIT"; Len = 2.6 }
    @{ Clip = "clip-wreck";    From = 0.0; Len = 4.0 }
    @{ Title = "SOMETHING FOLLOWS YOU HOME";     Sub = "THE CAMERAS SAY NOTHING IS THERE";      Len = 2.6 }
    @{ Clip = "clip-cctv";     From = 0.2; Len = 4.0 }
    @{ Clip = "clip-creature"; From = 0.4; Len = 4.2 }
    @{ Title = "ARES-VI";                        Sub = "FREE FOR WINDOWS  //  $Url";            Len = 4.0; Big = $true }
)
$Demo = @(
    @{ Clip = "clip-rover";    From = 0.4; Len = 2.6 }
    @{ Clip = "clip-station";  From = 0.6; Len = 2.4 }
    @{ Clip = "clip-watering"; From = 0.6; Len = 2.0 }
    @{ Clip = "clip-cctv";     From = 0.8; Len = 2.2 }
    @{ Clip = "clip-wreck";    From = 0.2; Len = 2.4 }
    @{ Clip = "clip-creature"; From = 1.0; Len = 2.4 }
)
$ThumbClip = "clip-wreck"; $ThumbAt = 2.5

# ---- Tools -----------------------------------------------------------------------
if (-not $FFmpeg) {
    $cmd = Get-Command ffmpeg -ErrorAction SilentlyContinue
    if ($cmd) { $FFmpeg = $cmd.Source }
    else {
        $FFmpeg = Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages" -Recurse -Filter ffmpeg.exe -ErrorAction SilentlyContinue |
            Select-Object -First 1 -ExpandProperty FullName
    }
}
if (-not $FFmpeg -or -not (Test-Path $FFmpeg)) { throw "ffmpeg not found. Install it (winget install Gyan.FFmpeg) or pass -FFmpeg." }
if (-not (Test-Path $Font)) { throw "Font not found: $Font" }

$needed = @($Teaser + $Demo | Where-Object { $_.Clip } | ForEach-Object { $_.Clip }) + $ThumbClip | Sort-Object -Unique
$missing = @($needed | Where-Object { -not (Test-Path (Join-Path $ClipRoot "$_.mp4")) })
if ($missing.Count -gt 0) { throw "Missing clips in Saved\MediaClips: $($missing -join ', '). Capture them with Capture-Media.ps1 first." }

if (Test-Path $Work) { Remove-Item $Work -Recurse -Force }
New-Item -ItemType Directory -Force $Work, $MediaDir, $ReleaseDir | Out-Null
Copy-Item $Font (Join-Path $Work "font.ttf")
$Ascii = New-Object System.Text.UTF8Encoding($false)
$Video = @("-c:v", "libx264", "-preset", "slow", "-crf", "19", "-pix_fmt", "yuv420p", "-r", "24")
$Inv = [System.Globalization.CultureInfo]::InvariantCulture
function Num([double]$x) { return $x.ToString("0.###", $Inv) }

function Invoke-FF([string[]]$FFArgs) {
    & $FFmpeg -y -loglevel error @FFArgs
    if ($LASTEXITCODE -ne 0) { throw "ffmpeg failed: $($FFArgs -join ' ')" }
}

# Renders one edit-list entry to segNN.mp4 (1280x720, 24 fps, H.264) inside the work folder.
function New-Segment($Entry, [int]$Index, [bool]$Fades) {
    $out = "seg{0:D2}.mp4" -f $Index
    $len = [double]$Entry.Len
    $fade = if ($Fades) { ",fade=t=in:st=0:d=0.35,fade=t=out:st=$(Num ($len - 0.35)):d=0.35" } else { "" }
    if ($Entry.Clip) {
        $src = Join-Path $ClipRoot "$($Entry.Clip).mp4"
        Invoke-FF (@("-ss", (Num $Entry.From), "-t", (Num $len), "-i", $src, "-vf", "scale=1280:720:flags=lanczos,setsar=1$fade") + $Video + @($out))
    } else {
        [System.IO.File]::WriteAllText((Join-Path $Work "t$Index.txt"), $Entry.Title, $Ascii)
        [System.IO.File]::WriteAllText((Join-Path $Work "s$Index.txt"), $Entry.Sub, $Ascii)
        $size = if ($Entry.Big) { 96 } else { 54 }
        $vf = "drawtext=fontfile=font.ttf:textfile=t$($Index).txt:fontcolor=0xE8B060:fontsize=$($size):x=(w-text_w)/2:y=(h-text_h)/2-28," +
              "drawtext=fontfile=font.ttf:textfile=s$($Index).txt:fontcolor=0x9C9286:fontsize=24:x=(w-text_w)/2:y=h/2+$([int]($size * 0.55) + 18)$fade"
        Invoke-FF (@("-f", "lavfi", "-i", "color=c=0x0B0A09:s=1280x720:r=24:d=$(Num $len)", "-vf", $vf) + $Video + @($out))
    }
    return $out
}

function Join-Segments([string[]]$Files, [string]$Out) {
    $list = ($Files | ForEach-Object { "file '$_'" }) -join "`n"
    [System.IO.File]::WriteAllText((Join-Path $Work "list.txt"), $list, $Ascii)
    Invoke-FF @("-f", "concat", "-safe", "0", "-i", "list.txt", "-c", "copy", $Out)
}

Push-Location $Work
try {
    # ---- Teaser ----------------------------------------------------------------------
    Write-Host "Cutting the teaser ($($Teaser.Count) segments) ..."
    $segs = @(); $i = 0
    foreach ($e in $Teaser) { $segs += New-Segment $e $i $true; $i++ }
    Join-Segments $segs "teaser_video.mp4"
    # Measure-Object can't read hashtable keys in Windows PowerShell 5.1, so add the lengths up by hand.
    $total = 0.0
    foreach ($e in $Teaser) { $total += [double]$e.Len }
    $teaser = Join-Path $ReleaseDir "ARES-VI-Teaser.mp4"
    if ($Silent) {
        Copy-Item "teaser_video.mp4" $teaser -Force
    } else {
        # Wind (filtered brown noise) over a slow 55 Hz drone with a faint fifth above it.
        $d = Num $total
        $audio = "anoisesrc=color=brown:amplitude=0.5:d=$d,lowpass=f=520,highpass=f=40,volume=0.55[wind];" +
                 "sine=frequency=55:d=$d,tremolo=f=0.18:d=0.7,volume=0.32[low];" +
                 "sine=frequency=82.4:d=$d,tremolo=f=0.11:d=0.8,volume=0.12[fifth];" +
                 "[wind][low][fifth]amix=inputs=3:normalize=0,afade=t=in:d=2,afade=t=out:st=$(Num ($total - 3)):d=3,alimiter=limit=0.8[a]"
        Invoke-FF @("-i", "teaser_video.mp4", "-filter_complex", $audio, "-map", "0:v", "-map", "[a]", "-c:v", "copy",
                    "-c:a", "aac", "-b:a", "128k", "-shortest", "-movflags", "+faststart", $teaser)
    }
    Write-Host ("  Teaser -> Release\ARES-VI-Teaser.mp4 ({0:N1} MB, {1} s)" -f ((Get-Item $teaser).Length / 1MB), (Num $total))

    # ---- README GIF ------------------------------------------------------------------
    Write-Host "Cutting the gameplay GIF ($($Demo.Count) clips) ..."
    $segs = @(); $i = 50
    foreach ($e in $Demo) { $segs += New-Segment $e $i $false; $i++ }
    Join-Segments $segs "demo.mp4"
    $gif = Join-Path $MediaDir "gameplay-demo.gif"
    $filter = "fps=$GifFps,scale=$($GifWidth):-1:flags=lanczos,split[a][b];[a]palettegen=max_colors=128:stats_mode=diff[p];" +
              "[b][p]paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle"
    Invoke-FF @("-i", "demo.mp4", "-filter_complex", $filter, "-loop", "0", $gif)
    Write-Host ("  GIF -> Documentation\media\gameplay-demo.gif ({0:N1} MB)" -f ((Get-Item $gif).Length / 1MB))

    # ---- Thumbnail -------------------------------------------------------------------
    [System.IO.File]::WriteAllText((Join-Path $Work "thumb1.txt"), "ARES-VI", $Ascii)
    [System.IO.File]::WriteAllText((Join-Path $Work "thumb2.txt"), "[ PLAY ]  TEASER", $Ascii)
    $thumb = Join-Path $MediaDir "trailer-thumbnail.jpg"
    $vf = "scale=1280:720,drawbox=x=0:y=ih*0.62:w=iw:h=ih*0.26:color=black@0.55:t=fill," +
          "drawtext=fontfile=font.ttf:textfile=thumb1.txt:fontcolor=0xE8B060:fontsize=84:x=(w-text_w)/2:y=h*0.645," +
          "drawtext=fontfile=font.ttf:textfile=thumb2.txt:fontcolor=white:fontsize=30:x=(w-text_w)/2:y=h*0.79"
    Invoke-FF @("-ss", (Num $ThumbAt), "-i", (Join-Path $ClipRoot "$ThumbClip.mp4"), "-frames:v", "1", "-vf", $vf, "-q:v", "3", $thumb)
    Write-Host "  Thumbnail -> Documentation\media\trailer-thumbnail.jpg"
} finally {
    Pop-Location
}
Write-Host "Done. Attach Release\ARES-VI-Teaser.mp4 to the release: Publish-Release.ps1 -ExtraAssets Release\ARES-VI-Teaser.mp4"
