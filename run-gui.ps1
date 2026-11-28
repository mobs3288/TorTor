# Convenience launcher for the current Windows dev build.
# Qt 6 DLLs come from MSYS2's mingw64 bin directory.
$env:PATH = "C:\msys64\mingw64\bin;" + $env:PATH
$exe = Join-Path $PSScriptRoot "build\gui\tortor.exe"
if (-not (Test-Path $exe)) {
    throw "Build first: cmake --build D:\TorTor\build\gui"
}
& $exe
