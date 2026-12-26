# Copies the staged plugin into OBS Studio's per-machine plugin folder
# (%ProgramData%\obs-studio\plugins\studio-ai-filters). Use -Uninstall to remove it.
# Replaces an install made under the old name, obs-ai-background (0.2.0 and earlier).
param([switch]$Uninstall)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$stage = Join-Path $root "dist\studio-ai-filters"
$dest = Join-Path $env:ProgramData "obs-studio\plugins\studio-ai-filters"
$legacy = Join-Path $env:ProgramData "obs-studio\plugins\obs-ai-background"

if (Get-Process obs64 -ErrorAction SilentlyContinue) {
    throw "OBS Studio is running. Close it first, then run this script again."
}

if ($Uninstall) {
    foreach ($dir in $dest, $legacy) {
        if (Test-Path $dir) {
            Remove-Item -Recurse -Force $dir
            Write-Host "Removed $dir"
        }
    }
    return
}

if (-not (Test-Path (Join-Path $stage "bin\64bit\studio-ai-filters.dll"))) {
    throw "Nothing staged in $stage. Run scripts\build.ps1 first."
}

New-Item -ItemType Directory -Force $dest | Out-Null
Copy-Item (Join-Path $stage "*") $dest -Recurse -Force
Write-Host "Installed to $dest"

if (Test-Path $legacy) {
    # Keep models the user added; the filter settings refer to them by file name.
    $models = Join-Path $dest "data\models"
    Get-ChildItem (Join-Path $legacy "data\models") -File -ErrorAction SilentlyContinue |
        Where-Object { -not (Test-Path (Join-Path $models $_.Name)) } |
        Copy-Item -Destination $models
    Remove-Item -Recurse -Force $legacy
    Write-Host "Removed the old install in $legacy"
}
Write-Host "Start OBS, right-click a video source > Filters > + > AI Background (blur / replace)."
