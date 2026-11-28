# Full pipeline: build GUI, create portable zip, create NSIS installer.
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$env:PATH = "C:\msys64\mingw64\bin;$env:PATH"

Write-Output "[1/3] Building GUI..."
cmake --build (Join-Path $root "build\gui")
if ($LASTEXITCODE -ne 0) { throw "GUI build failed (exit code $LASTEXITCODE)" }

function Invoke-Step {
    param([string]$Description, [string]$Script)
    Write-Output $Description
    & powershell -NoProfile -ExecutionPolicy Bypass -File $Script
    if ($LASTEXITCODE -ne 0) { throw "Failed: $Script (exit code $LASTEXITCODE)" }
}

Invoke-Step "[2/3] Building portable zip..." (Join-Path $PSScriptRoot "build-portable.ps1")

Invoke-Step "[3/3] Building installer..." (Join-Path $PSScriptRoot "build-installer.ps1")

Get-ChildItem (Join-Path $root "build\package") -File | Select-Object Name, Length
