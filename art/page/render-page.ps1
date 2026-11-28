# Renders the images that dress the Nexus descriptions of the family (page.html), transparent background,
# into art/page/<mod>/:
#   h-<slug>.png   section headers (1000x130), from <mod>/headers.txt ("slug|TITLE" per line, written by dress.pl)
#   divider.png    ornamental divider (1000x50)
#   features.png   the four strengths (1000x300)
# Usage: & .\art\page\render-page.ps1 bannerloot tombloot everycoincounts everycrumbcounts
# The fonts come from ../fonts (downloaded by ../render.ps1).
param([string[]]$Mods = @('bannerloot', 'tombloot', 'everycoincounts', 'everycrumbcounts'))
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$edge = 'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe'
$page = 'file:///' + ((Join-Path $here 'page.html') -replace '\\', '/')

function Shot($dir, $name, $size, $query) {
    # One profile per shot and a wait: Edge returns before the file is written, and shots in a row would race.
    $profile = Join-Path $env:TEMP "family-page-$name"
    $out = Join-Path $dir "$name.png"
    if (Test-Path $out) { Remove-Item $out }
    & $edge --headless=new --disable-gpu --hide-scrollbars --default-background-color=00000000 --virtual-time-budget=10000 `
        "--user-data-dir=$profile" "--window-size=$size" "--screenshot=$out" "$page`?$query" 2>$null
    for ($i = 0; $i -lt 40 -and -not (Test-Path $out); $i++) { Start-Sleep -Milliseconds 250 }
}
foreach ($mod in $Mods) {
    $dir = Join-Path $here $mod
    New-Item -ItemType Directory -Force $dir | Out-Null
    foreach ($line in Get-Content -Encoding utf8 (Join-Path $dir 'headers.txt')) {
        if (-not $line) { continue }
        $slug, $title = $line -split '\|', 2
        Shot $dir "h-$slug" '1000,130' ("mod=$mod&h=" + [uri]::EscapeDataString($title))
    }
    Shot $dir 'divider' '1000,50' "mod=$mod&divider"
    Shot $dir 'features' '1000,300' "mod=$mod&features"
    Get-ChildItem (Join-Path $dir '*.png') | Select-Object @{ n = 'Mod'; e = { $mod } }, Name, Length
}
