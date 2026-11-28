# Builds the per-user NSIS installer (unsigned in this dev environment).
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$qtBin = "C:\msys64\mingw64\bin"
$makensis = "C:\Program Files (x86)\NSIS\makensis.exe"
$env:PATH = "$qtBin;$env:PATH"

$work = Join-Path $root "build\package\installer"
$stage = Join-Path $work "stage"
$exe = Join-Path $root "build\gui\tortor.exe"

if (-not (Test-Path $exe)) { throw "Build the GUI first: cmake --build build\gui" }
if (-not (Test-Path $makensis)) { throw "NSIS not found at $makensis" }

Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Path $stage -Force | Out-Null

Copy-Item $exe $stage
Copy-Item (Join-Path $root "README.md") $stage
Copy-Item (Join-Path $root "LICENSE") $stage
Copy-Item (Join-Path $root "THIRD_PARTY_NOTICES.md") $stage
Copy-Item (Join-Path $root "assets\tortor.ico") $stage
Copy-Item -Recurse (Join-Path $root "docs") (Join-Path $stage "docs")
& (Join-Path $qtBin "windeployqt.exe") --no-translations --no-system-d3d-compiler `
    --no-opengl-sw (Join-Path $stage "tortor.exe") | Out-Null
& (Join-Path $PSScriptRoot "deploy-runtime.ps1") -Stage $stage -QtBin $qtBin
& (Join-Path $PSScriptRoot "sign.ps1") -Path (Join-Path $stage "tortor.exe")

Copy-Item (Join-Path $PSScriptRoot "tortor.nsi") $work
Copy-Item (Join-Path $root "assets\tortor.ico") $work
Push-Location $work
try {
    & $makensis "tortor.nsi"
} finally {
    Pop-Location
}
$installer = Join-Path $work "TorTor-0.2.11-setup.exe"
& (Join-Path $PSScriptRoot "sign.ps1") -Path $installer
Copy-Item $installer (Join-Path $root "build\package\TorTor-0.2.11-setup.exe") -Force
Write-Output "Installer: $(Join-Path $root 'build\\package\\TorTor-0.2.11-setup.exe')"
