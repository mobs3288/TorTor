# Milestone plan

Each milestone compiles, passes its tests, and is committed before the next
starts. Milestones M5b and M5c are inserted after M5 as requested.

Legend: **A** = acceptance criteria, **T** = tests, **CMD** = exact commands
(Commands shown are the canonical ones; the actual toolchain is selected by
`cmake --preset`.)

## Common setup

```bat
:: Windows (PowerShell), from repo root
vcpkg install --triplet x64-windows
cmake --preset windows-release
cmake --build --preset windows-release
ctest --preset windows-release --output-on-failure
```

```sh
# Linux / macOS
vcpkg install
cmake --preset linux-release     # or macos-release
cmake --build --preset linux-release
ctest --preset linux-release --output-on-failure
```

## M1 — bencode, metainfo, info-hash, path sanitization
- **A:** Bencode encode/decode with caps (depth 32, 64 MiB, 1M items, 16 MiB string),
  canonical info-dict extraction, single/multi-file parse, SHA-1 info-hash (SHA-256
  where v2 fields exist), path traversal rejection (`..`, absolute, drive, UNC,
  reserved names, symlink escape).
- **T:** `tests/unit/bencode_test.cpp`, `torrent_meta_test.cpp`, `path_sanitize_test.cpp`,
  `sha_test.cpp`; fuzz seeds for valid Linux-ISO torrents.
- **CMD:** `cmake --build --preset dev --target tortor_unit_tests && ctest --preset dev -R M1`

## M2 — tracker client (HTTP/BEP23 compact, UDP/BEP15) via proxy layer
- **A:** HTTP(S) announce with TLS verify, compact peer parsing, UDP announce with
  transaction IDs and retry, interval clamping, failure strings, all through
  `NetContext` (test proxy stub records every connection).
- **T:** local mock HTTP + UDP tracker; assert zero direct sockets.
- **CMD:** `ctest --preset dev -R M2`

## M3 — net layer: SOCKS5, interface binding, kill switch, leak test
- **A:** SOCKS5 (auth, remote DNS, UDP associate probe), bind to named interface,
  kill switch closes all sockets + pauses torrents on proxy/interface loss, no
  fallback, leak self-check reports proxy route.
- **T:** Docker SOCKS5 + simulated interface flap; packet-capture assertion of
  no off-path traffic; kill-switch trip < 1 s.
- **CMD:** `docker compose -f tests/integration/docker-compose.yml up -d && ctest --preset dev -R M3`

## M4 — peer protocol + MSE + single-peer download
- **A:** handshake, choke/unchoke, interested, have, bitfield, request/piece/cancel,
  keep-alive, MSE/PE handshake, SHA-1 verified piece, one peer → one complete file.
- **T:** loopback single-peer integration against local seeder (legal ISO).
- **CMD:** `ctest --preset dev -R M4`

## M5 — multi-peer engine, rarest-first, endgame, resume, seeding
- **A:** rarest-first + random first piece, request pipelining, endgame, ban bad
  peers, fast-resume + recheck, tit-for-tat + optimistic unchoke, per-torrent state.
- **T:** multi-peer swarm (3 leechers + seeder) in Docker; resume/recheck test.
- **CMD:** `ctest --preset dev -R M5`

## M5b — web seeds and performance tuning
- **A:** BEP 19 + BEP 17 via 1–8 parallel ranged HTTP(S) connections, proxy-routed,
  hash-verified; adaptive BDP pipelining; BEP 6 Fast Extension; peer scoring;
  preallocation (none/sparse/full); coalescing write cache; worker-pool hashing;
  io_uring/IOCP; global 200 / per-torrent 50 caps with fd back-off; optional uTP;
  Speed modes UI logic; benchmark harness.
- **T:** local HTTP seeder with range support; BDP window convergence test;
  benchmark harness with netem latency/loss.
- **CMD:** `ctest --preset dev -R M5b && benchmark/run_bench.sh --swarm 10 --latency 40ms --loss 1%`

## M5c — rate limiting, queueing, seeding rules
- **A:** token-bucket global + per-torrent limits (KiB/s) incl. optional overhead,
  alternative limits + weekly scheduler, max active downloads/seeds/total, drag
  order, force start bypass, seeding rules (ratio/minutes/inactivity) with selectable
  action (pause/stop/remove/remove+data), stop-after-complete option, LAN-peer
  exclusion (no-proxy only), upload slots + optimistic unchoke, live stats persisted.
- **T:** `rate_limiter_test.cpp` (accuracy under load, fairness), `seeding_rules_test.cpp`,
  `scheduler_test.cpp`, `queue_manager_test.cpp`.
- **CMD:** `ctest --preset dev -R M5c`

## M6 — magnet links + metadata exchange (BEP 9/10)
- **A:** magnet parse, `ut_metadata` fetch over extension protocol, metadata
  verification against info-hash, save/restore metadata to cache.
- **T:** local seeder serving metadata only; corrupt metadata rejected.
- **CMD:** `ctest --preset dev -R M6`

## M7 — Qt GUI
- **A:** main list with sorting/filter/search/context menu, detail tabs (General,
  Files, Peers, Trackers, Speed), sidebar filters/categories, add dialog,
  drag-and-drop, dark/light theme, HiDPI, tray + minimize-to-tray, shortcuts,
  settings dialog, persistent privacy status bar.
- **T:** Qt Test smoke tests for dialogs/models; manual UI checklist in `docs/UI_WIREFRAMES.md`.
- **CMD:** `ctest --preset dev -R M7 && ./build/dev/bin/tortor`

## M8 — folder management
- **A:** native `QFileDialog` everywhere, remember default/last/recent/favorite,
  per-torrent paths, incomplete + move-completed folders, per-category defaults,
  watch folders, existence/writability/free-space validation, missing-drive pause
  + status + resume, set-location with optional move, full persistence.
- **T:** temp-dir tests for sanitization, missing/unplugged drive simulation,
  watch-folder auto-add, persistence round-trip.
- **CMD:** `ctest --preset dev -R M8`

## M9 — installers, CI, signing
- **A:** Windows NSIS/WiX (.exe/.msi) with shortcuts, associations, uninstaller
  data-retention choice; Linux AppImage + .deb with .desktop/MIME; macOS signed
  + notarized .dmg; GitHub Actions matrix, checksums published.
- **T:** install/uninstall smoke test in CI VMs; signature verification.
- **CMD:** `cpack --config build/windows-release/CPackConfig.cmake -G NSIS`

## M10 — fuzzing, sanitizers, security review
- **A:** libFuzzer targets for bencode/torrent/peer/tracker/magnet, ASan/UBSan/TSan
  clean, static check that networking APIs appear only in `net/`, leak-capture test
  passing, final threat-model review.
- **T:** `ctest --preset asan`, `ctest --preset ubsan`, `ctest --preset tsan`,
  5-minute fuzz corpus runs per target.
- **CMD:** `ctest --preset asan --output-on-failure && ./build/fuzz/run_fuzzers.sh 300`
