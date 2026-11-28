# Third-party notices

TorTor's own source code is MIT-licensed (see `LICENSE`). The following components
are used at build time or bundled into the distributed packages and remain under
their own licenses.

| Component | Version | License | How it is used |
| --- | --- | --- | --- |
| Qt 6 (Core, Widgets, Network) | 6.12.1 | LGPL v3 / GPL v3 (Qt licensing) | GUI, sockets, TLS, settings. Linked dynamically; Qt DLLs are bundled in the installer and portable zip. |
| MinGW-w64 GCC | 16.2.0 | GPL with runtime exceptions | Compiler; `libgcc_s_seh-1.dll`, `libstdc++-6.dll` and `libwinpthread-1.dll` are bundled in both packages. |
| MSYS2 UCRT runtime | current | Multiple permissive licenses | C runtime in packages. |
| Microsoft Visual C++ runtime | current | Microsoft Visual C++ Redistributable license | `msvcp140.dll`, `vcruntime140.dll` and `vcruntime140_1.dll` are bundled for Qt's `dxcompiler.dll`. |
| CMake | 4.4.4 | BSD 3-Clause | Build system only. |
| Ninja | current | Apache 2.0 | Build backend only. |
| NSIS | 3.13 | zlib/libpng license | Builds the Windows installer; its license applies to generated installer stub code. |
| Authenticode signing | tooling included, certificate not bundled | — | `sign.ps1` signs release binaries when a certificate is supplied via CI secrets; unsigned builds are provided here. |

No third-party BitTorrent library is used: the bencode parser, SHA‑1/SHA‑256, peer
wire protocol, tracker clients, and filesystem containment code are implemented in
this repository.

Qt source and license texts are available from <https://www.qt.io>. If you redistribute
TorTor, include the Qt license texts and preserve the Qt shared libraries that were
shipped with your build, as required by the LGPL.

The TorTor emblem in `assets/` was supplied for this project and is bundled with the
application and documentation.
