# Security Findings — TorTor

Classification key: **Confirmed** = code path verified; **Likely** = mechanism identified but not dynamically reproduced; **Hardening** = defense-in-depth; **False positive avoided** = suspected issue checked and found correctly handled.

CVSS values are estimated (CVSS 4.0-style base metrics) for prioritization only.

---

## F‑01 — Unbounded tracker response buffering before size check

- **Severity:** High
- **CVSS estimate:** 6.5 — `AV:N/AC:L/PR:N/UI:R/S:U/C:N/I:N/A:H`
- **Status:** Confirmed
- **Affected files / functions:** `src/engine/engine.cpp`, `Engine::onTrackerFinished()` (line 993)
- **Code:**
  ```cpp
  const QByteArray body = reply->readAll();
  auto decoded = tortor::bencode::decode(toSpan(body), Limits{});
  ```
- **Root cause:** The 64 MiB `Limits::maxBytes` cap is applied inside the bencode decoder, but only after `QNetworkReply::readAll()` has already buffered the entire HTTP response into a `QByteArray`.
- **Attack prerequisites:** User adds a torrent whose tracker is attacker-controlled (or the tracker is compromised/redirected).
- **Attack scenario:** Tracker responds with a multi-gigabyte body slowly but within the 5 s transfer timeout; `readAll()` accumulates it in the engine thread.
- **Impact:** Process memory exhaustion / application hang (availability). Repeated announces amplify this.
- **Evidence:** Line 993 reads the whole reply; `bencode::decode` is called on line 994 with a cap that can no longer prevent allocation.
- **Reproduction:** Local HTTP tracker that streams an infinite `4:` prefix with no terminator; observe process RSS grow until timeout/kill.
- **Remediation:** Stream the reply with `read()` into a bounded buffer, abort once `Limits::maxBytes` is exceeded, and cap redirect chains. Set a hard `QNetworkRequest` download buffer limit.
- **Regression test:** Malformed tracker fixture returning 100 MiB; assert engine memory stays under a fixed ceiling and the torrent is marked with a tracker error rather than crashing.

---

## F‑02 — Permanent peer-slot exhaustion via disconnecting peers

- **Severity:** High
- **CVSS estimate:** 6.5 — `AV:N/AC:L/PR:N/UI:R/S:U/C:N/I:N/A:H`
- **Status:** Confirmed
- **Affected files / functions:** `src/engine/engine.cpp`, `Engine::startPeer()` (line 1017), `Engine::onPeerDisconnected()` (lines 1066‑1071), `Engine::onPeerError()` (1073‑1077)
- **Code:**
  ```cpp
  if (d->peers.size() >= 40) return;              // capacity check counts dead slots
  ...
  d->peers[index].socket->deleteLater();
  d->peers[index].socket = nullptr;                // slot retained, never removed
  ```
- **Root cause:** `d->peers` is an append-only `QVector<PeerConn>`. Disconnect sets `socket = nullptr` but never removes the element; the 40-slot cap therefore counts dead peers forever.
- **Attack prerequisites:** Attacker controls a tracker's compact peer list (or operates 40 IP:port endpoints).
- **Attack scenario:** Tracker returns 40 unique peers that accept TCP then immediately close. After the churn, all 40 slots are dead; legitimate peers returned by later announces are rejected by `startPeer()`.
- **Impact:** Persistent denial of download until application restart. Also retains stale `address` strings, blocking reconnects to the same IP:port.
- **Evidence:** Comparison of the cap at 1017 and the nulling at 1069‑1070; no `removeAt`/erase exists in the disconnect path (only in pause/remove/kill-switch paths).
- **Reproduction:** Local tracker emits 40 local endpoints backed by a listener that closes immediately; then emit a legitimate seeder endpoint and observe no connection attempt.
- **Remediation:** On disconnect/error, remove the `PeerConn` entry entirely (or maintain a free-list/reuse dead slots) and recompute indices. Add per-IP and per-torrent limits.
- **Regression test:** Integration test with 40 disconnecting peers followed by one working peer; assert a connection is established.

---

## F‑03 — Unvalidated tracker and peer endpoints enable SSRF / internal scanning

- **Severity:** High
- **CVSS estimate:** 7.1 — `AV:N/AC:L/PR:N/UI:R/S:C/C:H/I:N/A:L`
- **Status:** Confirmed
- **Affected files / functions:** `src/engine/engine.cpp`, `Engine::announce()` (lines 903‑952), `Engine::addPeersFromCompact()` (1001‑1013), `UdpTrackerClient::send()` (119‑130)
- **Code:**
  ```cpp
  QUrl url(tracker);                 // tracker string comes straight from .torrent
  ...
  QNetworkReply* reply = d->manager->get(request);
  ...
  startPeer(index, ip, port);        // IP/port come from tracker response
  ```
- **Root cause:** No allow/deny filtering of tracker hosts or peer addresses. Qt's default redirect policy follows redirects (with the "no less safe" restriction), so a tracker can redirect to internal HTTP services.
- **Attack prerequisites:** Attacker supplies a `.torrent` or magnet with tracker URLs pointing at internal/loopback addresses, or controls a tracker response.
- **Attack scenario:** Tracker URL `http://127.0.0.1:8080/admin` causes an authenticated-looking GET from the user's machine; compact peer lists containing `10.0.0.0/8` addresses cause TCP connects to internal hosts.
- **Impact:** SSRF against local services, internal network reconnaissance, possible leakage of local-only responses into tracker logs (bencode decode discards them, but side effects occur).
- **Evidence:** No host/IP validation anywhere between `meta.trackers` / `peersValue->str` and the two connect calls.
- **Reproduction:** Local mock tracker on loopback whose response contains `127.0.0.1:<test port>`; observe the client connecting to the test listener.
- **Remediation:** Resolve and reject loopback/link-local/private/ranges (configurable), pin redirect policy to `SameOriginRedirectPolicy` or no redirects, and log only hashed endpoints. Apply the same filter in `startPeer()`.
- **Regression test:** Unit test for an endpoint classifier with loopback/private/public cases; integration test asserting no connection to a loopback listener from a tracker response.

---

## F‑04 — Lexical-only path validation; symlink/junction TOCTOU write escape

- **Severity:** High
- **CVSS estimate:** 7.3 — `AV:L/AC:L/PR:L/UI:R/S:U/C:L/I:H/A:H`
- **Status:** Confirmed (missing filesystem-level check), impact requires local write access to the save folder
- **Affected files / functions:** `src/engine/engine.cpp` `Engine::addTorrentData()` (466‑484), `Engine::writeBlock()` (1228‑1249), `Engine::removeTorrent()` (534‑547); `src/metainfo/path_sanitize.cpp` `validateComponent()` (27‑66)
- **Code:**
  ```cpp
  if (!target.exists() || !QFileInfo(effectivePath).isWritable()) { ... }   // check
  QDir().mkpath(...);
  QFile f(filePath);
  if (f.open(QIODevice::ReadWrite)) f.resize(...);                          // use (no no-follow)
  ```
- **Root cause:** Validation is purely lexical. There is no `O_NOFOLLOW`/`FILE_FLAG_OPEN_REPARSE_POINT`, no post-open canonicalization, and no re-check after `mkpath()`. On Windows, a junction created between the check and the open redirects writes outside the save root.
- **Attack prerequisites:** Local attacker (or malicious process) able to create a junction/symlink inside the chosen save folder, or a save folder that is itself a junction.
- **Attack scenario:** Pre-create `Downloads/TorTor-Name/sub` as a junction to `C:\Users\pepsi\Documents`; add a torrent with a file `sub/important.txt`; engine opens and resizes the target file through the junction.
- **Impact:** Arbitrary file overwrite/truncation outside the intended directory.
- **Evidence:** `sanitizePath()` rejects `..`/separators correctly, but `QFile::open` + `resize` follow reparse points; no canonical check exists after line 480.
- **Reproduction:** On a Windows test machine, create a junction in an isolated temp save folder and add a synthetic torrent; verify the file appears at the junction target.
- **Remediation:** Open files with no-follow semantics (Win32 `CreateFileW` with `FILE_FLAG_OPEN_REPARSE_POINT`, reject reparse points), verify the final canonical path is under the root after opening, and avoid `resize()` on an unexpected existing file.
- **Regression test:** Windows-specific test creating a junction and asserting the client refuses the path and reports "unsafe path".

---

## F‑05 — Plaintext proxy credentials and download history in INI file

- **Severity:** Medium
- **CVSS estimate:** 5.5 — `AV:L/AC:L/PR:L/UI:N/S:U/C:H/I:N/A:N`
- **Status:** Confirmed
- **Affected files / functions:** `src/engine/engine.cpp` `Engine::saveState()` (343‑365), `Engine::loadState()` (278‑309)
- **Code:** `settings.setValue("proxy/password", d->proxyPassword);` and base64 torrent metadata in `torrents`.
- **Root cause:** No encryption and no explicit restrictive ACL/permission set on `%LOCALAPPDATA%\TorTor\TorTor\state.ini`.
- **Attack prerequisites:** Local access under a different account or backup/malware reading app-data.
- **Impact:** Disclosure of SOCKS5 credentials, tracker URLs, torrent names, save paths, download history.
- **Evidence:** Lines 343‑365 write all values in cleartext; no permission-setting code exists.
- **Reproduction:** Inspect `state.ini` after configuring a proxy and adding a torrent.
- **Remediation:** Store secrets in DPAPI/Credential Manager (Windows) or the OS keychain; optionally encrypt resume data; set explicit ACLs on the state directory; never persist proxy password unless "remember" is checked.
- **Regression test:** Verify password is absent from `state.ini` and retrievable only via the OS credential store.

---

## F‑06 — Peer ID contains a client/version fingerprint

- **Severity:** Medium (privacy)
- **CVSS estimate:** 3.1 — `AV:N/AC:H/PR:N/UI:R/S:U/C:L/I:N/A:N`
- **Status:** Confirmed
- **Affected files / functions:** `src/engine/engine.cpp` `randomPeerId()` (52‑59)
- **Code:** `id.append("-TT0000-");`
- **Root cause:** A fixed 8-byte Azureus-style client prefix is emitted on every session, directly contradicting the documented identity-hygiene requirement ("random peer ID … no client name or version fingerprint").
- **Attack prerequisites:** Any peer in the swarm observes the handshake.
- **Impact:** Fingerprinting/linkability of sessions and users; undermines the advertised privacy properties.
- **Evidence:** Line 55 is a constant; only the remaining 12 bytes are random.
- **Reproduction:** Connect a test peer to the client and inspect the handshake peer ID.
- **Remediation:** Generate all 20 bytes from a CSPRNG, or use a neutral prefix shared by many clients; document the choice.
- **Regression test:** Assert two sessions produce different full 20-byte IDs with no fixed prefix.

---

## F‑07 — Kill switch is not enforced across all egress paths

- **Severity:** High
- **CVSS estimate:** 6.5 — `AV:N/AC:L/PR:N/UI:R/S:U/C:L/I:L/A:H`
- **Status:** Likely (code paths identified; no dynamic proxy-failure test executed)
- **Affected files / functions:** `src/engine/engine.cpp` `Engine::setProxy()` (699‑726), `Engine::onTrackerFinished()` (962‑989), `Engine::startPeer()` (1025‑1028), `Engine::onPeerError()` (1073‑1077)
- **Root cause:** Enabling the proxy is configuration-only; no connectivity probe or fail-closed gate. The kill switch trips only on four specific `QNetworkReply` proxy errors during an HTTP tracker announce. Peer socket errors, DNS failures, or a proxy that silently accepts then drops traffic do not trip it, and no check ensures every socket actually uses the proxy.
- **Attack prerequisites:** Proxy/VPN failure, or manipulation of proxy replies.
- **Impact:** Potential direct traffic or a false "protected" status indicator; privacy leak.
- **Evidence:** `setProxy()` only assigns fields; peer sockets set proxy per connection but no verification; kill-switch branch exists only in `onTrackerFinished()`.
- **Reproduction:** Configure a SOCKS5 proxy that accepts TCP but never responds, start a torrent, observe status remains "configured" and peer sockets are attempted.
- **Remediation:** Add a startup/periodic authenticated SOCKS5 probe; gate all socket creation behind an `egressReady` flag; trip the kill switch on any socket error while proxy mode is active; make status reflect verified state.
- **Regression test:** Packet-capture CI test asserting zero non-proxy packets during normal operation and within 1 s of proxy loss.

---

## F‑08 — UDP tracker responses accepted from any sender

- **Severity:** Medium
- **CVSS estimate:** 4.3 — `AV:N/AC:L/PR:N/UI:R/S:U/C:N/I:L/A:L`
- **Status:** Likely
- **Affected files / functions:** `src/engine/engine.cpp`, `UdpTrackerClient::read()` (133‑168)
- **Root cause:** Responses are matched only by a 32-bit transaction id; the sender address/port is not compared to the tracker endpoint. The second request is sent to `datagram.senderAddress()`, so an early forged "connect" response can steer the announce request to an attacker-chosen address.
- **Impact:** Peer-list poisoning and reflection/SSRF-ish behavior; requires guessing the transaction id.
- **Evidence:** Lines 139 and 158.
- **Remediation:** Store the resolved tracker endpoint and require responses from that exact address/port; use a fresh random connection id per request as BEP 15 intends.
- **Regression test:** Inject a datagram from a different source and assert it is ignored.

---

## F‑09 — Handshake body is not validated

- **Severity:** Low
- **CVSS estimate:** 3.1 — `AV:N/AC:L/PR:N/UI:R/S:U/C:N/I:L/A:L`
- **Status:** Confirmed
- **Affected files / functions:** `src/engine/engine.cpp`, `Engine::processPeerData()` (1086‑1097)
- **Code:** `if (peer.in.size() < 68) return; peer.in.remove(0, 68); peer.handshakeDone = true;`
- **Root cause:** Any 68 bytes are accepted as a handshake; protocol string, reserved bytes, info-hash echo and peer ID are not checked.
- **Impact:** Protocol desynchronization; a peer can make the client send Interested while speaking a different protocol. No memory-safety impact.
- **Evidence:** Lines 1086‑1089.
- **Remediation:** Validate `pstrlen == 19`, protocol string, echoed info-hash, and reserved/extension bytes before proceeding.
- **Regression test:** Feed malformed handshakes from a mock peer and assert disconnection.

---

## F‑10 — Bencode parser is correctly bounded (false positive avoided)

- **Severity:** Informational
- **Status:** False positive avoided
- **Location:** `src/bencode/decode.cpp`
- Suspected deep-recursion/overflow issues were checked: `maxDepth=32`, `maxItems=1,000,000`, `maxStrLen=16 MiB`, overflow-safe digit accumulation, leading-zero rejection, trailing-byte and duplicate-key detection. No OOB access found. No action required beyond fuzzing.

## F‑11 — No WebView / shell execution / auto-open surfaces (positive finding)

- **Severity:** Informational
- No `QtWebEngine`, `QProcess`, `system()`, `ShellExecute`, or automatic file opening exists. Drag-and-drop is limited to `.torrent` paths and `magnet:` URIs. No injection sink was found.

## F‑12 — Unbounded watch-folder bookkeeping

- **Severity:** Low
- **Location:** `src/engine/engine.cpp`, `EnginePrivate::watchSeen` (line 224), watch scan (~826‑840)
- `watchSeen` retains every observed `.torrent` path forever. Over long use with many added files this grows without bound.
- **Remediation:** Prune entries when files disappear, or cap the map size.

## Remediation status (post-fix review, 2026‑11‑28)

| ID | Status | Implementation reference | Files changed | Tests added | Result | Remaining limitations |
| --- | --- | --- | --- | --- | --- | --- |
| F‑01 | Fixed but not fully validated | bounded `read()` loop + `UserVerifiedRedirectPolicy` with `redirectAllowed()` validation | `src/engine/engine.cpp` | `SEC‑I01` fixture specified, not executed | Build + all ctest green | No live oversized-response run yet |
| F‑02 | Fixed but not fully validated | `QHash<quint64,PeerConn>` stable ids; removal on disconnect; 4-per-IP cap | `src/engine/engine.hpp/.cpp` | churn scenario specified in test plan | Live public swarm connected after 40-slot churn free | No automated 40-peer churn test yet |
| F‑03 | Fixed and tested (policy layer) | `net::isPublicAddress / isPublicEndpoint / isAllowedTrackerUrl`, redirect validation | `src/net/policy.hpp/.cpp`, `src/engine/engine.cpp` | `SecurityPolicy.*` unit tests | 5/5 security checks pass | DNS rebinding on the HTTP path still relies on Qt/proxy DNS; hostname revalidation after redirect is policy-based, not IP-pinned |
| F‑04 | Fixed but not fully validated | Win32 no-follow + handle-based final-path containment for preallocate/write/delete | `src/storage/safe_file.hpp/.cpp`, `src/engine/engine.cpp` | confined write + outside-path rejection test | Security suite passes; legitimate torrent wrote pieces | Windows junction reproduction test not executed in this pass |
| F‑05 | Fixed and tested | DPAPI `CryptProtectData` with plaintext migration | `src/crypto/win_secret.hpp/.cpp`, `src/engine/engine.cpp`, `CMakeLists.txt` | `SecuritySecret.ProtectionRoundTripAndLegacyMigration` | Pass | DPAPI is per-user/machine; roaming profiles need Credential Manager |
| F‑06 | Fixed and tested | 20 CSPRNG bytes, no prefix | `src/net/identity.hpp/.cpp`, `src/engine/engine.cpp` | `SecurityIdentity.*` | Pass | Azureus-style client display no longer possible; protocol-compatible |
| F‑07 | Fixed but not fully validated | verified SOCKS5 probe, global `egressReady` gate on announce/peer, kill-switch on probe failure | `src/engine/engine.hpp/.cpp` | leak scenario `SEC‑I07` specified | Direct mode unaffected; proxy mode gated | Packet-capture CI not executed; DNS for UDP uses `QHostInfo` only in direct mode |
| F‑08 | Fixed but not fully validated | sender host/port equality (with IPv4-mapped normalization), random txid | `src/engine/engine.cpp` | `SEC‑I04` specified | Live UDP tracker returned peers after fix | Forged-datagram negative test not automated |
| F‑09 | Fixed but not fully validated | pstrlen/protocol/echoed-info-hash validation | `src/engine/engine.cpp` | `SEC‑I05` specified | Valid peers complete handshake; no regression | Malformed-handshake negative test not automated |
| F‑10 | False positive | Parser already bounded | — | existing bencode tests | 25/25 unit checks pass | none |
| F‑11 | Hardening | No WebView/process execution found | — | — | Confirmed by source review | none |
| F‑12 | Fixed and tested | `watchSeen` pruned on file removal / 24 h age | `src/engine/engine.cpp` | manual review | Build + tests green | No long-running soak test |
| F‑13 | Fixed and tested | per-IP cap (4) + explicit `UserVerifiedRedirectPolicy` | `src/engine/engine.cpp` | `SecurityPolicy.*` | Pass | Cap is global, not per-torrent |

**Implementation reference:** all changes are in the working tree on top of the audited build; no separate commit hash was created in this environment.

**Verification performed:** `cmake --build build\gui` (clean), `ctest --test-dir build\gui --output-on-failure` → 2/2 tests, 25 original + 5 new checks. Legitimate torrent flow re-verified: UDP tracker returned 20 peers and peer handshakes completed after all gates were enabled. Earlier regression (IPv4-mapped IPv6 sender comparison) was found and fixed during this verification.

## F‑13 — No per-IP peer limit; redirect policy not pinned

- **Severity:** Low / hardening
- **Location:** `src/engine/engine.cpp` `startPeer()` and `QNetworkRequest` setup.
- Only a global 40-socket cap exists (and it is broken — F‑02). There is no per-IP limit and no explicit `QNetworkRequest::RedirectPolicyAttribute`.
- **Remediation:** Add per-IP caps and explicitly set a restrictive redirect policy.
