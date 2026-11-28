# Roadmap to parity (phase plan)

This is the working plan for closing the gap between TorTor and mature clients
such as qBittorrent.

**Ground rules**

- **From scratch only.** The engine stays written in C++/Qt. No libtorrent, no
  fork of another client, no copying an engine wholesale.
- **Fail-closed stays.** Proxy-first egress and the kill switch are constraints
  on every phase, not features to trade away for speed.
- **Every phase ends green:** build, tests, and a commit/push before the next
  phase starts.

This document refines [MILESTONES.md](MILESTONES.md). Milestones track individual
implementations; this document tracks the order in which the big parity gaps get
closed. Security work is tracked in
[SECURITY_FINDINGS.md](SECURITY_FINDINGS.md) and
[SECURITY_TEST_PLAN.md](SECURITY_TEST_PLAN.md).

## What "comparable" means

A checklist, not a vibe:

- A torrent with **no tracker** completes using DHT and PEX.
- A bare `magnet:?xt=urn:btih:...` completes (metadata exchange works).
- Web-seed-only torrents complete, with every piece hash-verified.
- A 50-peer swarm downloads reliably; pieces arrive rarest-first, endgame
  finishes the last few, and a restart resumes without a full recheck.
- Hundreds of torrents can sit in the queue with limits and seeding rules that
  actually take effect.
- No off-path packets in a packet-capture leak test, including when the proxy
  drops.
- Windows **and** Linux builds pass CI; sanitizer and fuzz runs are clean.

## Current baseline (why the order matters)

- `src/engine/engine.cpp` is ~68 KB of QObject holding all session state; there
  are no unit tests for the engine itself.
- Peer messages handled are handshake, choke/unchoke, interested, request and
  piece; incoming `Have`/`Bitfield` are ignored. Piece selection is sequential
  from piece 0 with a 4-block pipeline and a 40-socket cap.
- There is no listening socket, so TorTor cannot accept inbound peers.
- DHT, PEX, LSD, uTP, MSE and the "speed mode" flags are display/settings only.
- Magnet links are parsed but metadata exchange is explicitly disabled.
- Only unit tests (`M1`) and one security suite run; no CI, no integration test,
  no fuzzing. Thirteen security findings exist, most only partially validated.

The first priority is therefore testability, not new features.

## Phase 0 — Foundation and verification (4–8 weeks)

- Local swarm harness: small tracker stub + legal ISO seeder + scripted leechers;
  assert an end-to-end download on loopback.
- Extract `TrackerClient`, `PeerSession`, `PieceManager`, `Storage` and
  `RateLimiter` out of `engine.cpp` behind interfaces; keep QtNetwork at the
  edge. Do **not** start an Asio rewrite — it is orthogonal to parity.
- CI on Windows and Linux: build, tests, ASan/UBSan; publish checksums.
- Close the audit: run the missing negative tests from
  [SECURITY_TEST_PLAN.md](SECURITY_TEST_PLAN.md) (malformed handshake, forged UDP
  datagram, 40-peer churn, junction escape, oversized tracker body) and add a
  packet-capture leak job.

**Exit:** `ctest` runs a real 3-peer download; no finding is left unvalidated.

## Phase 1 — Downloading engine (6–10 weeks)

- Honour incoming `Have` (4) and `Bitfield` (5).
- Rarest-first with randomized first piece; endgame with cancels.
- Adaptive request window sized from RTT instead of a fixed 4 blocks.
- BEP 6 Fast Extension: `have_all`, `have_none`, `suggest_piece`,
  `reject_request`, `allowed_fast`.
- Fast resume: persist a verified-piece bitfield; recheck only what is needed.
- Real uploading: tit-for-tat, rotating optimistic unchoke, upload slots,
  per-torrent token buckets.
- Remove the 40-peer cap; add a listening socket, per-IP/per-torrent/global caps
  and failure backoff.

**Exit:** a 50-peer swarm completes; restart resumes mid-download; ratio limits
actually stop seeding.

## Phase 2 — Discovery and metadata (8–12 weeks)

- Magnet metadata exchange (BEP 9 + extension protocol BEP 10).
- DHT (BEP 5), PEX (BEP 11), LSD (BEP 14) — all disabled in proxy mode.
- Tracker tiers, scrape, failover, and SOCKS UDP-associate so UDP trackers work
  through the proxy (today they are skipped).
- Web seeds (BEP 19 + BEP 17) with ranged HTTP, hash-verified.

**Exit:** trackerless torrent completes; bare magnet completes; web-seed-only
torrent completes.

## Phase 3 — Transport and the privacy differentiator (8–12 weeks)

- Actual MSE/PE handshake (the current checkbox and status label are cosmetic).
- uTP (BEP 29), opt-in and disabled under strict proxy mode.
- One egress path for every socket, including UDP and DHT; trip the kill switch
  on any egress error, not only the four HTTP errors handled today. This is
  where TorTor can be better than mature clients.
- IP filtering / blocklists.

**Exit:** packet capture shows zero off-path packets in normal use and within
one second of proxy loss.

## Phase 4 — Scale, UX and portability (ongoing)

- Torrent creation, per-file priorities, sequential download toggle, RSS,
  search plugins, WebUI.
- Queue scheduler (max active downloads/seeds, force start, priority) and
  seeding rules with real actions.
- Atomic per-torrent resume state; hundreds of torrents without UI stalls.
- Cross-platform: abstract `safe_file` (Win32 no-follow → POSIX `O_NOFOLLOW`)
  and `win_secret` (DPAPI → Keychain / Secret Service).

**Exit:** Linux build runs the same test suite; 200 torrents idle without lag.

## Phase 5 — Release quality (continuous)

Fuzz targets for bencode, `.torrent`, peer messages, tracker responses and
magnet links; sanitizers; 24-hour soak runs; signed builds with published
checksums.

## Effort summary

| Phases | Scope | Full-time estimate |
| --- | --- | --- |
| 0 | Testability, CI, audit closure | 4–8 weeks |
| 1 | Downloading/seeding behaviour | 6–10 weeks |
| 2 | Discovery and metadata | 8–12 weeks |
| 3 | Transport and egress guarantees | 8–12 weeks |
| 4–5 | Scale, UX, portability, hardening | Ongoing |

Phases 0–2 (~6–9 months full-time) reach "credible small client"; full parity
with a 20-year-old codebase is a multi-year effort. Revisit this plan after
each phase and update the checklist above with measured results.
