# Security Remediation Plan — TorTor

This plan is ordered by risk reduction per unit of work. **Do not start M‑level feature work until P0 items are closed and regression-tested.**

## P0 — Must fix before any public release

| Order | Finding | Change | Acceptance criteria |
| --- | --- | --- | --- |
| 1 | F‑01 | Stream HTTP tracker replies into a bounded buffer; abort after `Limits::maxBytes`; cap redirects explicitly. | 100 MiB hostile reply never exceeds a fixed memory ceiling; test passes under ASan. |
| 2 | F‑02 | Remove `PeerConn` entries on disconnect/error; reuse slots; add per-IP and per-torrent caps. | 40 hostile disconnects followed by a legitimate peer still results in a connection. |
| 3 | F‑03 | Introduce an endpoint filter (loopback, link-local, private, IPv6 ULA, metadata ranges) applied to tracker URLs, redirect targets, and compact peer lists. | Mock torrent pointing at `127.0.0.1` produces no connection; public endpoints still work. |
| 4 | F‑04 | Safe file creation: no-follow/reparse-point rejection on Windows, canonical post-open path check under save root, re-check after `mkpath`. | Junction test is refused with a clear status; legitimate multi-file torrents still download. |
| 5 | F‑07 | Fail-closed egress: verified SOCKS5 probe before any socket creation; global `egressReady` gate; trip kill switch on any socket error in proxy mode; status reflects verified state. | Packet-capture CI shows zero non-proxy packets, including after proxy loss. |

## P1 — Fix in the same release cycle

| Finding | Change | Acceptance criteria |
| --- | --- | --- |
| F‑05 | Move proxy password to Windows Credential Manager/DPAPI; stop storing raw torrent bytes unless needed; set explicit ACLs on app-data. | `state.ini` contains no plaintext secret; state still restores. |
| F‑06 | Replace `randomPeerId()` with 20 CSPRNG bytes. | Two sessions differ; no fixed prefix in handshake. |
| F‑08 | Validate UDP tracker sender address/port against resolved endpoint. | Forged datagram from another source is ignored. |

## P2 — Hardening / follow-up

| Finding | Change |
| --- | --- |
| F‑09 | Validate handshake pstrlen, protocol string, echoed info-hash, reserved bytes. |
| F‑12 | Prune or cap `watchSeen`. |
| F‑13 | Explicit redirect policy, per-IP connection caps, TLS redirect downgrade checks. |

## Implementation notes (do not redesign)

- All changes stay inside the existing engine + net layer; the single-threaded engine model and queued-signal UI boundary are preserved.
- F‑04 should be implemented in `storage/` as a small `safeOpen()` helper rather than duplicating Win32 calls in three engine functions.
- Endpoint filtering belongs in one `net::isAllowedEndpoint()` helper used by both `announce()` and `startPeer()`.
- Avoid adding dependencies: use Qt APIs where possible (`QHostAddress::isLoopback()`, `isPrivate()`, `isLinkLocal()`), Win32 only for the no-follow file open.

## Regression gates

1. `ctest` unit suite (currently 25 checks) remains green.
2. New negative tests from `SECURITY_TEST_PLAN.md` are added to `ctest`.
3. ASan/UBSan builds clean; TSan where supported.
4. Leak test with packet capture passes on Windows CI runner.
5. Manual UI regression: add, pause, resume, stop seeding, recheck, set location, remove with data.

## Implementation outcome (2026‑11‑28)

Implemented: F‑01 (bounded reply + validated redirects), F‑02 (stable peer ids, slot reclamation, 4-per-IP cap), F‑03 (endpoint policy), F‑04 (handle-based confined file I/O), F‑05 (DPAPI), F‑06 (CSPRNG peer id), F‑07 (verified egress gate), F‑08 (UDP sender validation), F‑09 (handshake validation), F‑12 (watch pruning), F‑13 (per-IP cap + redirect policy).

Build: clean. Tests: `ctest --test-dir build\gui` → 2/2 suites, 30 checks total. Legitimate torrent re-verified against a live public swarm after the changes.

Not yet executed: packet-capture leak test, oversized-response fixture, 40-peer churn fixture, Windows junction fixture, sanitizer/fuzz runs. These remain in `SECURITY_TEST_PLAN.md` and are the reason several items are recorded as "Fixed but not fully validated" rather than "Fixed and tested".

## Verification rule

No finding may be marked fixed until its reproduction test fails on the unpatched build and passes on the patched build. This audit intentionally made no production changes, so none of the findings are currently remediated.
