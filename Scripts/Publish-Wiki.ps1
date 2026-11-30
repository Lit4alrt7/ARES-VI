<#
.SYNOPSIS
    Mirrors Documentation/wiki/ to the repository's GitHub Wiki tab.

.DESCRIPTION
    The pages are written and reviewed in the repository (Documentation/wiki/*.md); this script copies
    them into the wiki's own Git repository (<repo>.wiki.git) and pushes.

      - Home.md becomes the wiki home page, _Sidebar.md / _Footer.md the sidebar and footer.
      - Links between pages ("02-Gameplay-and-Systems.md#rover") lose their ".md", which is how
        wiki pages link to each other. Links to repository files stay absolute.
      - Pages that no longer exist in Documentation/wiki/ are removed from the wiki.

    One-time setup: GitHub only creates the wiki's repository after the first page is saved on the
    web. Open the Wiki tab, click "Create the first page", then "Save page". This script replaces
    that page with Home.md.

    Authentication is whatever Git already uses for this repository (Git Credential Manager).

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File Scripts\Publish-Wiki.ps1
#>
[CmdletBinding()]
param(
    [string]$Message = "Update wiki from Documentation/wiki"
)

$ErrorActionPreference = "Stop"
$ProjectRoot = Split-Path -Parent $PSScriptRoot
$Source      = Join-Path $ProjectRoot "Documentation\wiki"
if (-not (Test-Path (Join-Path $Source "Home.md"))) { throw "Documentation\wiki\Home.md not found." }

$remote = git -C $ProjectRoot remote get-url origin
if ($remote -notmatch 'github\.com[:/](?<owner>[^/]+)/(?<repo>[^/.]+?)(\.git)?$') { throw "origin is not a GitHub URL: $remote" }
$WikiUrl = "https://github.com/$($Matches.owner)/$($Matches.repo).wiki.git"

$Work = Join-Path ([System.IO.Path]::GetTempPath()) ("wiki-" + [guid]::NewGuid().ToString("N").Substring(0, 8))
$env:GIT_TERMINAL_PROMPT = "0"
git clone --quiet $WikiUrl $Work 2>$null
if ($LASTEXITCODE -ne 0) {
    Write-Host ""
    Write-Host "The wiki repository doesn't exist yet." -ForegroundColor Yellow
    Write-Host "Open https://github.com/$($Matches.owner)/$($Matches.repo)/wiki, click 'Create the first page', then 'Save page'."
    Write-Host "Then run this script again."
    exit 1
}

try {
    # Same author identity as the main repository.
    $name  = git -C $ProjectRoot config user.name
    $email = git -C $ProjectRoot config user.email
    if ($name)  { git -C $Work config user.name  $name }
    if ($email) { git -C $Work config user.email $email }

    # Remove wiki pages that are no longer in the source folder.
    $keep = @(Get-ChildItem $Source -Filter *.md | ForEach-Object { $_.Name })
    Get-ChildItem $Work -Filter *.md | Where-Object { $keep -notcontains $_.Name } | ForEach-Object {
        git -C $Work rm --quiet -- $_.Name
    }

    # Copy pages; turn "](Page.md)" / "](Page.md#anchor)" into wiki links.
    $utf8 = New-Object System.Text.UTF8Encoding($false)
    foreach ($page in Get-ChildItem $Source -Filter *.md) {
        $text = [System.IO.File]::ReadAllText($page.FullName, [System.Text.Encoding]::UTF8)
        $text = [regex]::Replace($text, '\]\((?!https?:|#)([^)\s#]+)\.md(#[^)\s]*)?\)', ']($1$2)')
        [System.IO.File]::WriteAllText((Join-Path $Work $page.Name), $text, $utf8)
    }

    git -C $Work add -A
    $changes = git -C $Work status --porcelain
    if (-not $changes) { Write-Host "Wiki is already up to date."; return }
    git -C $Work commit --quiet -m $Message
    git -C $Work push --quiet origin HEAD
    if ($LASTEXITCODE -ne 0) { throw "git push to the wiki failed." }
    Write-Host "Wiki published: https://github.com/$($Matches.owner)/$($Matches.repo)/wiki" -ForegroundColor Green
}
finally {
    Set-Location $ProjectRoot
    Remove-Item $Work -Recurse -Force -ErrorAction SilentlyContinue
}
