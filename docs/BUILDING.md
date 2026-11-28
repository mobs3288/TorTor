# Building TorTor from source (Windows)

This is for developers. End users should use the installer or portable archive.

## Prerequisites

1. Install **MSYS2** (winget: `winget install --id MSYS2.MSYS2`).
2. In an MSYS2 shell install the toolchain and Qt:

   ```bash
   pacman -Syu
   pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake \
             mingw-w64-x86_64-ninja mingw-w64-x86_64-qt6-base
   ```

3. Install **NSIS** if you want to build the installer:
   `winget install --id NSIS.NSIS`.

## Configure and build

```powershell
cd D:\TorTor
$env:PATH = "C:\msys64\mingw64\bin;" + $env:PATH
cmake -S . -B build/gui -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_CXX_COMPILER=C:/msys64/mingw64/bin/g++.exe `
  -DCMAKE_PREFIX_PATH=C:/msys64/mingw64 -DTORTOR_WERROR=OFF
cmake --build build/gui
ctest --test-dir build/gui --output-on-failure
```

The executable is `build\gui\tortor.exe`.

## Package

```powershell
powershell -ExecutionPolicy Bypass -File installer\windows\build-all.ps1
```

or simply double-click `installer\windows\build-all.bat`. This produces:

- `build\package\TorTor-0.2.1-portable.zip`
- `build\package\TorTor-0.2.1-setup.exe`

Both packages include the Qt runtime DLLs collected by `windeployqt`, plus the
MinGW compiler runtime and the Visual C++ runtime that `windeployqt` leaves out.
`deploy-runtime.ps1` verifies the full DLL dependency closure and fails the build
if anything non-system is missing. The installer uses the bundled emblem as its
icon and registers `.torrent` / `magnet:` handlers.

## Notes

- The current release builds are **unsigned**. Configure Authenticode signing in CI
  before public distribution.
- `TORTOR_WERROR=ON` enables warnings-as-errors; the GUI target is currently built
  with it off while platform-specific warnings are being cleaned up.
- The core unit tests use a built-in harness; set `-DTORTOR_USE_GTEST=ON` only after
  providing GoogleTest through your package manager.
