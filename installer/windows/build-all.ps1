# Full pipeline: build GUI, create portable zip, create NSIS installer.
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$env:PATH = "C:\msys64\mingw64\bin;$env:PATH"

Write-Output "[1/3] Building GUI..."
cmake --build (Join-Path $root "build\gui")

Write-Output "[2/3] Building portable zip..."
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "build-portable.ps1")

Write-Output "[3/3] Building installer..."
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "build-installer.ps1")

Get-ChildItem (Join-Path $root "build\package") -File | Select-Object Name, Length
