# Security Audit — TorTor BitTorrent Client

**Audit date:** 2026-11-28
**Auditor role:** Senior Application Security Engineer / C++ Security Specialist
**Scope:** All source under `src/`, build files, installer scripts, and persistent state handling.
**Rules followed:** audit-first; no production code was modified during this assessment; no real user files or third-party systems were used as targets.

---

## 1. Executive summary

TorTor is a Qt 6 Widgets desktop client with a custom C++20 BitTorrent implementation. The core parsers are bounded and the piece path verifies SHA‑1 before writing data — both are positive findings. However, the current build has **three high-severity availability/integrity issues** and several medium privacy/network issues. The most serious practical problems are not classic memory-corruption bugs; they are resource-management and trust-boundary failures in the tracker/peer layer.

**Overall assessment:** Not ready for public release as a privacy/security product. The issues in `SECURITY_FINDINGS.md` (F‑01 through F‑04) must be fixed first. No confirmed remote code execution was found, but a malicious torrent/tracker can reliably degrade or permanently disable downloading, and can use the client to touch internal network addresses.

### Severity distribution

| Severity | Confirmed | Likely / needs validation | Hardening / informational |
| --- | --- | --- | --- |
| High | 4 (F‑01, F‑02, F‑03, F‑04) | 1 (F‑07) | 0 |
| Medium | 2 (F‑05, F‑06) | 1 (F‑08) | 1 (F‑12) |
| Low | 1 (F‑09) | 0 | 3 (F‑10, F‑11, F‑13) |
| Critical | 0 | 0 | 0 |

---

## 2. Architecture and trust boundaries

```
Untrusted: .torrent file / magnet URI
        │  metainfo::parse + path_sanitize  (bounded parser, TB1)
        ▼
Engine (single QThread, owns all mutable torrent state)
        │
        ├─► Tracker URLs (http/https/udp) ──► QNetworkAccessManager / QUdpSocket  (TB2)
        ├─► Peer endpoints (IP:port) ──────► QTcpSocket peer-wire state machine   (TB3)
        └─► Save folder files ─────────────► QFile create / resize / write        (TB4)
        │
        ▼
Snapshots (immutable copies) ──queued signals──► Qt GUI thread
```

- **TB1:** torrent bytes → parser. Enforced with caps (`common::Limits`: 64 MiB, depth 32, 1M items, 16 MiB string).
- **TB2:** tracker replies → engine. Only partially enforced: decode caps are applied *after* the whole reply is buffered.
- **TB3:** peer bytes → state machine. Length cap 2 MiB; no handshake validation; peer slots are never reclaimed.
- **TB4:** validated path → filesystem. Validation is lexical only; no `O_NOFOLLOW` / post-open canonicalization.

Threading: engine and its `QNetworkAccessManager`, sockets, timer and `QSettings` live in one worker `QThread`; UI consumes copied snapshots. No shared mutable state crosses threads, which removes a large class of races.

---

## 3. Threat model (condensed)

| ID | Adversary | Capability | Relevant findings |
| --- | --- | --- | --- |
| T1 | Malicious torrent author | Controls metadata, file paths, tracker list | F‑01, F‑03, F‑04, F‑06 |
| T2 | Malicious tracker operator | Controls HTTP/UDP responses and peer lists | F‑01, F‑02, F‑03, F‑08 |
| T3 | Malicious peer | Sends arbitrary wire messages, disconnects | F‑02, F‑09 |
| T4 | Local attacker | Can create junctions/symlinks in save folder, read app-data | F‑04, F‑05 |
| T5 | Network observer | Passive/active network access | F‑06, F‑07 |

Limits of the threat model: Tor/proxy exit IP is visible by design; this audit treats proxy/VPN as trusted egress, not as anonymity against a global adversary.

---

## 4. Findings summary

| ID | Title | Severity | Status | Primary location |
| --- | --- | --- | --- | --- |
| F‑01 | Unbounded tracker response buffering before size check | High | Confirmed | `engine.cpp:993` |
| F‑02 | Permanent peer-slot exhaustion via disconnecting peers | High | Confirmed | `engine.cpp:1017,1066-1071` |
| F‑03 | Unvalidated tracker/peer endpoints enable SSRF and internal scanning | High | Confirmed | `engine.cpp:903-952,1001-1012` |
| F‑04 | Lexical-only path validation; symlink/junction TOCTOU write escape | High | Confirmed | `engine.cpp:466-484`; `path_sanitize.cpp:27-66` |
| F‑05 | Plaintext proxy credentials and download history in INI | Medium | Confirmed | `engine.cpp:343-365,278-309` |
| F‑06 | Peer ID contains client fingerprint `-TT0000-` | Medium | Confirmed | `engine.cpp:52-59` |
| F‑07 | Kill switch is not enforced across all egress paths | High | Likely | `engine.cpp:699-726,962-989` |
| F‑08 | UDP tracker responses accepted from any sender | Medium | Likely | `engine.cpp:133-161` |
| F‑09 | Handshake body is not validated | Low | Confirmed | `engine.cpp:1086-1097` |
| F‑10 | Bencode parser correctly bounded | Info | False positive avoided | `bencode/decode.cpp` |
| F‑11 | No WebView / shell execution / auto-open surfaces | Info | Positive finding | whole repo |
| F‑12 | Watch-folder `watchSeen` grows without bound | Low | Confirmed | `engine.cpp:224,826-840` |
| F‑13 | No per-IP peer limit or redirect policy pinning | Low | Hardening | `engine.cpp:1016-1034,949` |

Full technical detail, evidence and reproduction steps are in `SECURITY_FINDINGS.md`.

---

## 5. Positive findings (verified, not assumed)

1. **Bencode decoding is bounded.** `bencode/decode.cpp` checks `maxBytes`, `maxDepth`, `maxItems`, `maxStrLen`, leading zeros, integer overflow (`(max-digit)/10`), truncated strings, trailing bytes, and dict key ordering/duplicates. No OOB read was found in the parser.
2. **Piece data is verified before being written.** `engine.cpp:1155-1171` computes SHA‑1 of the assembled piece and only calls `writeBlock()` on a match. Bad pieces increment `badPieces` and the peer is disconnected after 3.
3. **Block double-counting was eliminated.** `receivedBlocks` (`engine.cpp:224,1141`) prevents 100%+ progress from duplicate blocks.
4. **No telemetry, no update pings, no analytics, no MAC enumeration** in the codebase.
5. **No WebEngine/Electron/embedded browser**, no `QProcess`/`system()`/shell execution, no automatic opening of downloaded files.
6. **HTTPS uses Qt's default certificate validation**; no "ignore SSL errors" call exists.
7. **UDP trackers are skipped when a proxy is enabled** (`engine.cpp:906-911`), matching the leak-prevention claim.

---

## 6. Final assessment — explicit answers

1. **Can a malicious torrent compromise the user's filesystem?** Not directly by path strings alone — `sanitizePath()` rejects `..`, absolute paths, drive letters, UNC, ADS and reserved names, and a unit test covers this. However, **F‑04** means that with a pre-existing junction/symlink in the save folder, file creation/resize can escape the intended directory. So: **yes, conditionally (local precondition required)**.

2. **Can a malicious peer crash or compromise the client?** No confirmed memory corruption. A peer can cause **permanent download unavailability (F‑02)** by connecting and disconnecting, and can waste up to ~80 MiB of buffering across 40 peers. No RCE path was found.

3. **Can a malicious tracker execute arbitrary code or manipulate local resources?** No code execution. It can **buffer an arbitrarily large response (F‑01)** to exhaust memory, steer the client to internal addresses (**F‑03**), and exhaust peer slots (**F‑02**).

4. **Can the client be exploited remotely without user interaction?** No fully zero-interaction path: the user must add a torrent. Once added, tracker/peer processing is automatic, so the attack surface is reachable with only the initial user action.

5. **Can an attacker cause a persistent denial of service?** **Yes (F‑02)** — peer slots are never reclaimed, so after 40 hostile disconnects the client will never accept another peer until restart. F‑01 provides a transient memory DoS.

6. **Are there memory safety vulnerabilities?** No confirmed buffer overflow/UAF in the audited code. All indexing into piece hashes is bounds-checked (`engine.cpp:1138-1141`), and the parser uses overflow-safe arithmetic. F‑01 is a memory-exhaustion issue, not a memory-safety violation.

7. **Are there unsafe Windows API or process execution paths?** No process creation or shell execution found. The NSIS installer performs expected per-user registry writes. DLLs are loaded from the application directory; because the default install directory is user-writable (`%LOCALAPPDATA%`), a same-user process could replace them — a local, same-privilege concern (informational).

8. **Are dependencies introducing known security risks?** No known CVEs are asserted in this offline audit. The dependency set is small (Qt 6.12.1, MinGW GCC 16.2.0, CMake/Ninja, NSIS 3.13). See `SECURITY_DEPENDENCIES.md`.

9. **Five highest-priority issues:** F‑01 (unbounded tracker reply), F‑02 (peer-slot exhaustion), F‑03 (SSRF/internal scanning), F‑04 (symlink/junction TOCTOU), F‑07 (kill switch not fail-closed everywhere).

10. **What must be fixed before public release?** All four confirmed High findings (F‑01…F‑04), plus validation that the kill switch actually covers every egress path (F‑07). Then add streaming limits to tracker responses, peer reclamation, endpoint filtering, `O_NOFOLLOW`-equivalent safe file creation on Windows, and the sanitizer/fuzz test suite described in `SECURITY_TEST_PLAN.md`.

---

## 8. Post-remediation addendum (2026‑11‑28)

After the audit, all High findings received fixes and partial validation; see `SECURITY_FINDINGS.md` "Remediation status". Updated answers to the final questions:

1. Filesystem escape via path strings: **no**. Via a pre-existing junction: **fixed in code** (handle-based confined I/O), but the Windows junction fixture is still pending.
2. Malicious peer crash: no memory corruption found. Permanent slot exhaustion: **fixed** (stable peer ids, slot reclamation, per-IP cap) and a live swarm still connects.
3. Malicious tracker: oversized responses now bounded; redirects validated; internal/private endpoints blocked by policy.
4. Zero-interaction exploitation: still **no** — user must add a torrent.
5. Persistent DoS: F‑02 fixed in code; automated churn fixture pending.
6. Memory safety: no confirmed memory-safety bug; F‑01 was exhaustion, now bounded.
7. Unsafe process execution: none found; unchanged.
8. Dependencies: unchanged inventory; installer still unsigned, package pins still pending.
9. Top five: F‑01…F‑04 and F‑07 — all addressed in code.
10. Before public release: complete the remaining dynamic fixtures (packet capture, oversized response, churn, junction, malformed handshake), run sanitizers/fuzzers, sign the installer, and pin dependency hashes.

## 7. Audit limitations

- Static review plus targeted source-level inspection; no ASan/UBSan/TSan or fuzz campaign was executed in this phase (the toolchain is available; the plan is in `SECURITY_TEST_PLAN.md`).
- CVSS vectors are estimates based on the described attack prerequisites, not vendor-assigned scores.
- Dependency CVE data was not queried online; no CVE identifiers are claimed.
- Windows junction behavior was reasoned from the code path, not reproduced with a live junction in this phase; F‑04 is therefore "Confirmed (code-level)" for the missing check, with impact requiring a local precondition.
