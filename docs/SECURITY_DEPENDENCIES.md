# Dependency & Supply-Chain Inventory — TorTor

No CVE identifiers are asserted in this document: the audit was performed offline and no vulnerability database was queried. Versions below were read directly from the local toolchain.

## 1. Runtime dependencies

| Component | Version | Source | Notes |
| --- | --- | --- | --- |
| Qt 6 Core / Widgets / Network | 6.12.1 | MSYS2 `mingw-w64-x86_64-qt6-base` | Provides GUI, sockets, TLS via Qt Network backend, SOCKS5 proxy engine, `QSettings`. |
| Qt platform plugin `qwindows` | 6.12.1 | Same package | Bundled by `windeployqt` into packages. |
| MSYS2 UCRT runtime | current | MSYS2 | C runtime for MinGW build. |
| MinGW GCC | 16.2.0 | MSYS2 `mingw-w64-x86_64-gcc` | Build toolchain only. |
| Clang (LLVM‑MinGW UCRT) | 23.1.6 | winget `MartinStorsjo.LLVM-MinGW.UCRT` | Used for the core/unit-test builds. |
| CMake | 4.4.4 | winget / MSYS2 | Build system. |
| Ninja | current | winget | Build backend. |
| NSIS | 3.13 | winget `NSIS.NSIS` | Installer compiler. |

Not used: vcpkg, Conan, OpenSSL directly, libtorrent, spdlog, SQLite, GoogleTest (a built-in test harness is used unless `TORTOR_USE_GTEST=ON`).

## 2. Source-level dependencies

- The bencode decoder, SHA‑1/SHA‑256 implementations, path sanitizer, UDP tracker client, and peer-wire state machine are implemented in-tree — no third-party parser or crypto library is on the hostile-input path.
- `QNetworkAccessManager` handles HTTP(S) trackers. Qt's default certificate validation applies; there is no `ignoreSslErrors()` call.
- `QUdpSocket` handles BEP 15 UDP trackers.
- `QTcpSocket` handles peer connections; `QNetworkProxy` applies SOCKS5 when configured.

## 3. Packaging / supply-chain observations

1. **Signing is configured but not active by default.** `sign.ps1` signs the bundled executable and the NSIS installer when `TORTOR_SIGN_PFX` is provided (with the password and timestamp URL kept in CI secrets). Builds without a certificate remain unsigned and trigger SmartScreen warnings, as with `TorTor-0.2.1`. A signing certificate must be supplied before public distribution.
2. **No SBOM / pinned hashes.** MSYS2 and winget packages are not pinned by hash in the repo. A compromised package mirror or update could inject code into builds. Add a lockfile/manifest with package versions and SHA‑256 hashes in CI.
3. **DLL search order.** Both the portable zip and the installer place Qt DLLs next to `tortor.exe`. Windows loads from the application directory first. The installer default directory is `%LOCALAPPDATA%\TorTor`, which is writable by the user (and by any process running as that user). A same-privilege local attacker could replace a DLL — a local persistence technique, not a remote privilege escalation. Consider per-machine install with ACLs, or code signing + DLL verification.
4. **Installer registry writes.** Per-user `.torrent` and `magnet` handlers are registered under `HKCU\Software\Classes`. This is expected behavior but should be clearly surfaced during install and cleanly removed by the uninstaller.
5. **Uninstaller cleanup.** The "keep data" branch deletes the executable, uninstaller, `platforms`, and `styles` but leaves other bundled DLLs and `docs` behind. Functional/hygiene issue; fix before release.
6. **Update channel.** There is no auto-update mechanism, which is good for supply-chain safety. Any future updater must download through the proxy, verify a signature, and publish checksums.

## 4. Recommended CI controls

- `pacman -Q` / `winget list` exported as a version manifest per build, stored as a release artifact.
- Checksum file (`SHA256SUMS`) published next to installer and portable zip.
- Pin NSIS/CMake/Qt versions; rebuild reproducibly in a clean runner.
- Run OSV-Scanner or equivalent against the exported manifest weekly; fail on new high/critical findings.
- Sign installer and portable executable with an Authenticode certificate in release CI (certificate stored in CI secrets, not in the repo).

## 5. Dependency-related attack surface

| Attack | Feasibility | Mitigation |
| --- | --- | --- |
| Malicious tracker response exploiting Qt parser | Low (Qt is mature) | Keep Qt updated; fuzz our bencode layer. |
| DLL side-loading from app directory | Local only | Sign binaries; restrict install directory ACLs. |
| tampered portable zip | Medium if downloaded over HTTP | Publish signed checksums; serve over HTTPS. |
| Dependency confusion via vcpkg | N/A — vcpkg unused | If adopted, pin registry baseline. |
| Compromised MSYS2 package | Low but real | Pin versions/hashes; isolated build runner. |
