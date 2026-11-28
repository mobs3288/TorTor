# Threat model — TorTor

Version 0.1 (architecture phase). This document is intentionally explicit about
residual risk. A privacy tool that overclaims is worse than no privacy tool.

## 1. Assets

| Asset | Why it matters |
| --- | --- |
| **User's real IP address** | Correlates identity ↔ torrent activity; ISP log subpoena |
| **DNS queries** | Leak browsing/announce intent even if payload is obfuscated |
| **User identity in protocol** | Peer ID / user agent strings can fingerprint or identify |
| **Local files outside save root** | Path traversal could overwrite arbitrary user files |
| **Resume data / settings** | Contains save paths, torrent names, sometimes IP-like strings |
| **Integrity of downloaded data** | Malicious peers could inject corrupt or malicious files |
| **Process integrity** | Remote input must not yield code execution in the client |

## 2. Adversaries and capabilities

| ID | Adversary | Capability | Goal |
| --- | --- | --- | --- |
| A1 | **ISP / network observer** | Passive capture, deep packet inspection, DNS logging | Learn that the user is torrenting and with whom |
| A2 | **Global passive adversary** | Correlates exit traffic with entry traffic (Tor-style) | De-anonymize proxy/VPN user |
| A3 | **Malicious peer** | Sends hostile wire messages, bad pieces, huge fields | Crash, corrupt files, fingerprint, DoS |
| A4 | **Malicious tracker** | Sends oversized/hostile responses, fake peer lists | Crash, fingerprint, steer connections |
| A5 | **Malicious .torrent / magnet** | Crafted paths, huge fields, symlink tricks | Write outside save root, crash, fingerprint |
| A6 | **Local attacker / other user** | Reads app-data files | Recover history, paths, resume data |
| A7 | **Proxy/VPN operator** | Sees all exit traffic | Learn user's torrent activity (trusted by design) |
| A8 | **LAN observer** | Sees local broadcasts | Discover the client (mitigated with proxy-only) |

## 3. Trust boundaries

```
 [Hostile Internet]  ──TB1──> [net/ parsers] ──> [engine, trusted in-process]
 [Torrent file]      ──TB2──> [metainfo + path sanitizer]
 [UI user input]     ──TB3──> [engine command validation (re-validates everything)]
 [App-data on disk]  ──TB4──> [persistence layer]
 [Proxy/VPN]         ──TB5──> [treated as untrusted: replies validated, no implicit trust]
```

**TB1 / TB2 are the critical boundaries.** All data crossing them is bounded and
validated *before allocation*. Parser limits: 64 MiB total, depth 32, 1M items,
16 MiB max string, 64 KiB max peer message (with configurable piece block 16 KiB).

## 4. Attack surface and mitigations

| Surface | Threat | Mitigation |
| --- | --- | --- |
| Bencode decoder | depth/count/integer overflow → crash | `Limits` caps, checked multiplication, no recursion beyond depth cap, integer range checks |
| `TorrentMeta` parsing | huge piece list, duplicate keys, bad hashes | caps + strict field types + canonical info-dict extraction for hash |
| Path handling (TB2) | `..`, absolute, drive letters, UNC, reserved names, symlink escape | `metainfo::sanitizePath`; resolve under root; open with no-follow where available; re-check after folder returns |
| Piece data | bad data injected | SHA-1 verify before writing; ban peers after N bad pieces; endgame duplicates verified separately |
| Peer wire messages | length-prefix overflow, huge payloads | parse caps, state machine per peer, per-peer buffer limits, connection caps |
| Tracker responses | huge peer list, fake intervals | compact parsing with caps, interval clamps, peer IP validation + IP filter |
| Magnet links | hostile `xt`/`tr`/`dn` params | URI length cap, percent-decode validation, hash hex validation, tracker count cap |
| MSE/PE | weak DH, downgrade, cleartext fallback | DH public key validation, DH secret zero-check, documented as obfuscation **not** encryption against active attacker |
| HTTPS trackers | MITM | OpenSSL certificate + hostname verification, no "ignore errors" option |
| SOCKS5 replies | malicious proxy | bounded reply parsing, auth required when configured, remote DNS (never local), no UDP unless associate probed |
| Disk writes | arbitrary file overwrite | save-root confinement, no auto-open, executable extension warning |
| Settings/resume | tampering, info leak | per-user app-data, restrictive perms (0600/Windows ACL), optional encryption at rest, no IP/MAC stored |
| Logging | IP/MAC leak | hash/truncate peer IDs; redact IPs by default; no MAC enumeration anywhere in codebase |
| Resource exhaustion | thousands of sockets/connections | 200 global / 50 per-torrent caps, per-IP cap, back-off on fd exhaustion, token buckets |
| Update check | telemetry beacon | opt-in only, through proxy, no other network call in the app |

## 5. Privacy-specific controls

1. **Proxy-first egress** — `net::NetContext` is the sole socket factory. A CI
   static check rejects `socket()`/`connect()`/`getaddrinfo()` outside `net/`.
2. **Kill switch fails closed** — trip ⇒ close all sockets + pause all torrents,
   no direct fallback. Armed by default.
3. **Leak prevention matrix** — with SOCKS5: DHT/PEX/LSD/UPnP/incoming disabled;
   UDP trackers disabled unless UDP associate verified. With VPN bind: same
   except UDP features may be enabled if the user accepts the risk shown in UI.
4. **Identity hygiene** — random peer ID per session (no client/version string),
   generic/blank user agent, randomizable port, no hostname/username in requests.
5. **IP/MAC** — never logged, stored, or transmitted; no MAC enumeration API calls.
6. **Zero telemetry** — no analytics, no update pings; optional user-initiated
   update check only, through proxy.

## 6. Residual risks — accepted, not hidden

| Risk | Severity | Why it remains / how we tell the user |
| --- | --- | --- |
| Proxy/VPN operator sees exit IP and traffic | High | By design; proxy is a trusted egress. Documented in `PRIVACY_LIMITS.md` and surfaced in UI. |
| Global passive adversary can deanonymize | High | Out of scope; BitTorrent's long-lived swarms are inherently linkable. Documented. |
| MSE/PE is obfuscation, not confidentiality | Medium | RC4-based and vulnerable to active attacks; it mainly defeats DPI signature matching. Stated in docs/UI. |
| Web seeds reveal IP to the seed host | Medium | Routed through proxy; if VPN-bind mode, host sees VPN IP. UI notes this. |
| Correlated timing across torrents | Medium | Not solved; recommend VPN-bind + single-session behaviour. |
| Malicious proxy can deny service or inject peers | Medium | Trusted egress; peer validation limits impact but not disclosure. |
| Resume data may contain torrent names/paths | Low | User-controlled; optional encryption at rest; file permissions restricted. |
| Executable files downloaded | Low | Never auto-opened; warning shown; user chooses. |

## 7. Verification plan (M10)

- Packet-capture CI test: start SOCKS5 proxy + local tracker/seeder in Docker,
  run a legal torrent, assert **zero** packets leave via the default interface
  (including DNS), and assert kill-switch trip closes sockets within 1 s.
- Grep-based static check for forbidden network/DNS/MAC APIs outside allowed modules.
- Fuzzers for all parsers with ASan/UBSan; TSan run on the engine + UI snapshot path.
- Third-party security review before 1.0 release (documented as a release gate).
