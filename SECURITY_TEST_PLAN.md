# Security Test Plan — TorTor

All tests must run against isolated temporary directories and controlled local peers/trackers. **Never use user files or third-party systems as targets.**

## 1. Existing coverage (baseline)

- `tests/unit/sha_test.cpp` — SHA‑1/SHA‑256 known vectors and incremental hashing.
- `tests/unit/bencode_test.cpp` — malformed integers, trailing bytes, depth/item limits, unsorted/duplicate dict keys, raw info-dict extraction.
- `tests/unit/path_sanitize_test.cpp` — `..`, absolute, drive, UNC, reserved names, ADS, whitespace, component count.
- `tests/unit/torrent_meta_test.cpp` — single/multi-file, tracker tiers, web seeds, private flag, path traversal rejection, piece-count mismatch, missing info dict.

Run: `ctest --preset dev --output-on-failure` (currently 100% pass).

## 2. New unit tests to add

| Test ID | Target | Case | Expected |
| --- | --- | --- | --- |
| SEC‑01 | bencode fuzz seeds | 10k mutated valid torrents | no crash/ASan report, parser returns error |
| SEC‑02 | bencode | depth 33, 1,000,001 items, 17 MiB string | `BadDepth` / `TooLarge`, bounded time |
| SEC‑03 | torrent meta | `pieces` length not divisible by 20 | rejected |
| SEC‑04 | torrent meta | piece index > piece count in peer response | peer disconnected, no write |
| SEC‑05 | path sanitize | fullwidth solidus, Unicode confusables, trailing dots/spaces | rejected or verified non-separator |
| SEC‑06 | endpoint filter | loopback, `127.0.0.1`, `10.0.0.1`, `192.168.0.1`, `169.254.1.1`, `[::1]`, public IP | only public allowed |
| SEC‑07 | rate/resource | compact peer list with 1000 entries | at most configured cap connections |
| SEC‑08 | state | proxy password stored | absent from `state.ini` |

## 3. Integration tests (Docker or local processes)

All on loopback with mock components only.

### SEC‑I01 — Hostile tracker response (F‑01)
1. Start local HTTP tracker that streams > 64 MiB with no terminator.
2. Add a synthetic torrent pointing only at it.
3. Observe process RSS and engine status.
- **Pass:** RSS stays below a fixed ceiling; torrent reports tracker error; no crash.

### SEC‑I02 — Peer slot exhaustion (F‑02)
1. Local tracker returns 40 local endpoints backed by a listener that accepts then closes.
2. Then return one working seeder endpoint.
3. **Pass:** client connects to the working seeder.

### SEC‑I03 — SSRF / internal scan (F‑03)
1. Local tracker returns `127.0.0.1:<test listener>` in compact peers.
2. **Pass:** no connection to the listener; endpoint rejected and logged as hash.

### SEC‑I04 — UDP tracker sender spoof (F‑08)
1. Local UDP tracker implementation responds from a second socket with a correct transaction id.
2. **Pass:** forged response ignored.

### SEC‑I05 — Malformed peer wire messages (F‑09)
Mock peer sends:
- 4-byte length `0xFFFFFFFF`
- length 2,000,001 (above cap)
- 68 arbitrary bytes as handshake
- Piece message with index out of range / offset beyond piece length
- Unsolicited piece/choke transitions
- Keep-alive flood
- **Pass:** peer disconnected, engine alive, no file writes, no unbounded buffer growth.

### SEC‑I06 — Filesystem escape (F‑04, Windows-specific)
1. Create temp save root.
2. Create junction `save/<torrent name>/sub -> outside_dir`.
3. Add synthetic torrent with file `sub/target.bin`.
4. **Pass:** client refuses to open/create through the junction; `outside_dir` unchanged.

### SEC‑I07 — Kill switch leak test (F‑07)
1. Configure SOCKS5 proxy on loopback; run one torrent with a local seeder reachable only through the proxy.
2. Capture packets on the non-proxy interface (or use a second NIC/VM in CI).
3. Kill the proxy mid-transfer.
4. **Pass:** zero packets outside the proxy before and after kill; all torrents paused within 1 s.

### SEC‑I08 — Cancellation / concurrency
- Pause, resume, remove, recheck, and set-location while peers are active, repeatedly, under TSan.
- **Pass:** no UAF/crash; peer indices remain valid.

## 4. Fuzzing targets (M10)

| Target | Harness input | Instrumentation |
| --- | --- | --- |
| `fuzz_bencode` | arbitrary bytes | ASan/UBSan, 5 min corpus |
| `fuzz_torrent` | arbitrary `.torrent` bytes | ASan/UBSan, 5 min |
| `fuzz_peer` | byte stream fed to message parser | ASan/UBSan + state assertions |
| `fuzz_tracker` | HTTP compact + UDP datagrams | ASan/UBSan |
| `fuzz_magnet` | URI strings | ASan/UBSan |

Corpus seeds must be synthetic/legal (e.g., generated torrents for a text file).

## 5. Sanitizer and static analysis

- Debug + ASan/UBSan: `cmake --preset asan && ctest --preset asan`.
- TSan on engine + UI snapshot path where the platform supports it.
- MSVC `/W4 /WX /guard:cf /GS`; GCC/Clang `-Wall -Wextra -Wpedantic -Wconversion -Werror`.
- Static grep guard: networking APIs (`connectToHost`, `writeDatagram`, `QHostInfo::lookupHost`) must appear only in engine/net code, never in UI code.

## 6. Dependency scanning

Weekly CI job: export MSYS2 package versions (`pacman -Q`) and check against OSV/NVD. Fail the build on new high/critical advisories in Qt, OpenSSL (if linked by Qt), or zlib.

## 7. Execution status after remediation

Executed:
- Unit suite `ctest --preset dev` (25 checks) — pass.
- New `tortor_security_tests` (5 checks): endpoint policy, hostname allowance, peer-id randomness/no-prefix, DPAPI round-trip + legacy migration, confined write and outside-path rejection — pass.
- Live legitimate torrent: UDP tracker returned 20 peers, handshakes validated, peer connections established with all new gates enabled.
- Manual verification caught and fixed an IPv4-mapped IPv6 sender-comparison regression in F‑08 before completion.

Remaining (documented, not executed in this pass):
- SEC‑I01 oversized tracker response
- SEC‑I02 40-peer churn fixture
- SEC‑I03 loopback SSRF fixture
- SEC‑I04 forged UDP sender fixture
- SEC‑I05 malformed handshake fixture
- SEC‑I06 Windows junction fixture
- SEC‑I07 packet-capture leak test
- ASan/UBSan/TSan and fuzz campaigns

## 8. Fixtures

- `tests/fixtures/malformed/` — truncated bencode, oversized strings, invalid piece hashes, hostile filenames (no real content).
- `tests/fixtures/legal/` — generated torrent for a small text file, used for positive flow tests only.
- Mock tracker/peer scripts live under `tests/integration/` and bind only to loopback.
