# Builds a self-contained portable zip (Qt DLLs included).
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$qtBin = "C:\msys64\mingw64\bin"
$env:PATH = "$qtBin;$env:PATH"

$stage = Join-Path $root "build\package\portable\TorTor"
$zip = Join-Path $root "build\package\TorTor-0.2.11-portable.zip"
$exe = Join-Path $root "build\gui\tortor.exe"

if (-not (Test-Path $exe)) { throw "Build the GUI first: cmake --build build\gui" }
Remove-Item -Recurse -Force $stage -ErrorAction SilentlyContinue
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

New-Item -ItemType Directory -Path (Split-Path $zip -Parent) -Force | Out-Null
Remove-Item -Force $zip -ErrorAction SilentlyContinue
Compress-Archive -Path $stage -DestinationPath $zip
Write-Output "Portable package: $zip"
