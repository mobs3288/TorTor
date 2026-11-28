# windeployqt bundles the Qt libraries and plugins but not the compiler runtime.
# Copy the runtime DLLs a MinGW Qt build needs, then verify that no non-system
# dependency is missing from the staged package.
param(
    [Parameter(Mandatory = $true)][string]$Stage,
    [Parameter(Mandatory = $true)][string]$QtBin
)

$ErrorActionPreference = "Stop"

# Required by tortor.exe itself and by nearly every Qt6 DLL / plugin.
$mingwRuntime = @("libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll")
foreach ($dll in $mingwRuntime) {
    $src = Join-Path $QtBin $dll
    if (-not (Test-Path $src)) { throw "MinGW runtime DLL not found: $src" }
    Copy-Item $src (Join-Path $Stage $dll) -Force
}

# Qt 6 deploys dxcompiler.dll, which is MSVC-built and needs the Visual C++
# runtime. It is not guaranteed to be present on a clean Windows install.
$system32 = Join-Path $env:windir "System32"
$msvcRuntime = @("msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll")
foreach ($dll in $msvcRuntime) {
    $src = Join-Path $system32 $dll
    if (Test-Path $src) {
        Copy-Item $src (Join-Path $Stage $dll) -Force
    } else {
        Write-Warning "Could not bundle $dll. The target machine needs the Visual C++ Redistributable."
    }
}

# Anything shipped by Windows (System32) is fine; everything else must be staged.
$objdump = Join-Path $QtBin "objdump.exe"
if (-not (Test-Path $objdump)) {
    Write-Warning "objdump.exe not found; skipping DLL dependency verification."
    return
}

$binaries = @(Get-ChildItem -LiteralPath $Stage -Recurse -File |
    Where-Object { $_.Extension -in @(".dll", ".exe") })
$present = @{}
foreach ($file in $binaries) { $present[$file.Name.ToLowerInvariant()] = $true }

$missing = @{}
foreach ($file in $binaries) {
    $deps = & $objdump -p $file.FullName 2>$null |
        Select-String -Pattern "DLL Name:\s*(.+)" |
        ForEach-Object { $_.Matches[0].Groups[1].Value.Trim().ToLowerInvariant() }
    foreach ($dep in $deps) {
        if ($present.ContainsKey($dep)) { continue }
        # API sets (api-ms-win-*, ext-ms-win-*) are virtual OS contracts, not files.
        if ($dep -match "^(api|ext)-ms-win-") { continue }
        if (Test-Path -LiteralPath (Join-Path $system32 $dep)) { continue }
        $missing[$dep] = $true
    }
}
if ($missing.Count -gt 0) {
    throw "Unresolved DLL dependencies in $Stage :`n  " + (($missing.Keys | Sort-Object) -join "`n  ")
}
Write-Output "DLL check OK: $($binaries.Count) binaries staged, all dependencies resolved."
