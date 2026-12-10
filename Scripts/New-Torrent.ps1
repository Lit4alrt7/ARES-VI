<#
.SYNOPSIS
    Creates a .torrent and a magnet link for the packaged zip, with the GitHub release as a web seed.

.DESCRIPTION
    Reads Release\release-info.json (written by Package-Windows.ps1) and hashes the zip into a standard
    single-file BitTorrent v1 metainfo file:

        Release\ARES-IV-Win64.torrent   the torrent (attach it to the GitHub release)
        Release\MAGNET.txt              the magnet link and the info hash

    The torrent carries a web seed (BEP 19) pointing at the version-specific GitHub download
    https://github.com/<owner>/<repo>/releases/download/<Tag>/<zip>, so any client that supports web seeds
    (qBittorrent, Transmission, Deluge, BiglyBT ...) can download it even when nobody is seeding. Peers who
    do seed make it faster and keep it alive if GitHub is unreachable.

    Run it AFTER the final zip exists and BEFORE (or right after) publishing: the web seed only works once
    the zip is uploaded under that tag, and the hash is tied to that exact file.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File Scripts\New-Torrent.ps1 -Tag v0.2.1
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)] [string]$Tag,

    # Public trackers help peers find each other. The web seed works without them.
    [string[]]$Trackers = @(
        "udp://tracker.opentrackr.org:1337/announce",
        "udp://open.stealth.si:80/announce",
        "udp://tracker.torrent.eu.org:451/announce"
    ),

    # 0 = choose automatically (about 1000-2000 pieces).
    [int]$PieceKiB = 0
)

$ErrorActionPreference = "Stop"
$ProjectRoot = Split-Path -Parent $PSScriptRoot
$ReleaseDir  = Join-Path $ProjectRoot "Release"
$InfoPath    = Join-Path $ReleaseDir "release-info.json"
if (-not (Test-Path $InfoPath)) { throw "Release\release-info.json not found. Run Scripts\Package-Windows.ps1 first." }
$info    = [System.IO.File]::ReadAllText($InfoPath) | ConvertFrom-Json
$ZipPath = Join-Path $ReleaseDir $info.zip
if (-not (Test-Path $ZipPath)) { throw "$($info.zip) not found in Release\." }

$remote = git -C $ProjectRoot remote get-url origin
if ($remote -notmatch 'github\.com[:/](?<owner>[^/]+)/(?<repo>[^/.]+?)(\.git)?$') { throw "origin is not a GitHub URL: $remote" }
$WebSeed = "https://github.com/$($Matches.owner)/$($Matches.repo)/releases/download/$Tag/$($info.zip)"

# ---- Bencoding -------------------------------------------------------------------
# Strings are byte strings; dictionary keys must be sorted by their raw bytes.
$Utf8 = New-Object System.Text.UTF8Encoding($false)

function Write-Bytes([System.IO.Stream]$S, [byte[]]$B) { $S.Write($B, 0, $B.Length) }
function Write-Ascii([System.IO.Stream]$S, [string]$T) { Write-Bytes $S ([System.Text.Encoding]::ASCII.GetBytes($T)) }

function Write-BValue([System.IO.Stream]$S, $Value) {
    if ($Value -is [byte[]]) {
        Write-Ascii $S ("{0}:" -f $Value.Length); Write-Bytes $S $Value
    } elseif ($Value -is [string]) {
        $b = $Utf8.GetBytes($Value); Write-Ascii $S ("{0}:" -f $b.Length); Write-Bytes $S $b
    } elseif ($Value -is [int] -or $Value -is [long]) {
        Write-Ascii $S ("i{0}e" -f $Value)
    } elseif ($Value -is [System.Collections.IDictionary]) {
        Write-Ascii $S "d"
        $keys = [string[]]@($Value.Keys)
        [System.Array]::Sort($keys, [System.StringComparer]::Ordinal)   # ASCII keys: ordinal = raw byte order
        foreach ($k in $keys) { Write-BValue $S ([string]$k); Write-BValue $S $Value[$k] }
        Write-Ascii $S "e"
    } elseif ($Value -is [System.Collections.IEnumerable]) {
        Write-Ascii $S "l"
        foreach ($item in $Value) { Write-BValue $S $item }
        Write-Ascii $S "e"
    } else {
        throw "Cannot bencode a value of type $($Value.GetType().FullName)"
    }
}

function ConvertTo-Bencode($Value) {
    $ms = New-Object System.IO.MemoryStream
    Write-BValue $ms $Value
    return ,$ms.ToArray()
}

# ---- Piece hashes ------------------------------------------------------------------
$length = (Get-Item $ZipPath).Length
if ($PieceKiB -le 0) {
    $PieceKiB = 256
    while (($length / ($PieceKiB * 1KB)) -gt 2000 -and $PieceKiB -lt 16384) { $PieceKiB *= 2 }
}
$pieceLength = $PieceKiB * 1KB
Write-Host ("Hashing {0} ({1:N0} MB) in {2} KiB pieces ..." -f $info.zip, ($length / 1MB), $PieceKiB)

$sha1   = [System.Security.Cryptography.SHA1]::Create()
$pieces = New-Object System.IO.MemoryStream
$buffer = New-Object byte[] $pieceLength
$fs = [System.IO.File]::OpenRead($ZipPath)
try {
    while ($true) {
        $filled = 0
        while ($filled -lt $pieceLength) {
            $n = $fs.Read($buffer, $filled, $pieceLength - $filled)
            if ($n -le 0) { break }
            $filled += $n
        }
        if ($filled -eq 0) { break }
        $hash = $sha1.ComputeHash($buffer, 0, $filled)
        $pieces.Write($hash, 0, $hash.Length)
        if ($filled -lt $pieceLength) { break }
    }
} finally {
    $fs.Dispose()
}

# ---- Metainfo ------------------------------------------------------------------------
$infoDict = [ordered]@{
    "length"       = [long]$length
    "name"         = [string]$info.zip
    "piece length" = [long]$pieceLength
    "pieces"       = [byte[]]$pieces.ToArray()
}
$torrent = [ordered]@{
    "info"          = $infoDict
    "url-list"      = @($WebSeed)
    "comment"       = "$($info.game) $($info.version) - $WebSeed"
    "created by"    = "$($info.game) release tools"
    "creation date" = [long][DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
}
if ($Trackers.Count -gt 0) {
    $torrent["announce"] = [string]$Trackers[0]
    $torrent["announce-list"] = @($Trackers | ForEach-Object { , @([string]$_) })
}

$infoHash = ($sha1.ComputeHash((ConvertTo-Bencode $infoDict)) | ForEach-Object { $_.ToString("x2") }) -join ""
$torrentPath = Join-Path $ReleaseDir ([IO.Path]::ChangeExtension($info.zip, ".torrent"))
[System.IO.File]::WriteAllBytes($torrentPath, (ConvertTo-Bencode $torrent))

$magnet = "magnet:?xt=urn:btih:$infoHash&dn=$([uri]::EscapeDataString($info.zip))&xl=$length&ws=$([uri]::EscapeDataString($WebSeed))"
foreach ($t in $Trackers) { $magnet += "&tr=$([uri]::EscapeDataString($t))" }

$magnetPath = Join-Path $ReleaseDir "MAGNET.txt"
$lines = @(
    "$($info.game) $($info.version) ($Tag)",
    "File:      $($info.zip) ($length bytes)",
    "SHA-256:   $($info.sha256)",
    "Info hash: $infoHash",
    "Web seed:  $WebSeed",
    "",
    $magnet
)
[System.IO.File]::WriteAllLines($magnetPath, $lines, $Utf8)

Write-Host "Torrent:   $torrentPath"
Write-Host "Info hash: $infoHash"
Write-Host "Magnet:    $magnetPath"
Write-Host "Attach the .torrent to the $Tag release (Publish-Release.ps1 does it automatically when it exists)."
