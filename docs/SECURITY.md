# Security policy — TorTor

## Supported versions

Security fixes are provided for the latest released minor version only.

## Reporting a vulnerability

**Do not open a public GitHub issue for a security bug.**

- Use GitHub's private "Report a vulnerability" (Security → Advisories) on the
  repository, or email `security@tortor.invalid` (replace with real address before release).
- Include: affected version/platform, reproduction steps, a minimal torrent or
  peer message if relevant, and impact assessment.
- You should receive an acknowledgement within 72 hours. We will coordinate a
  fix and disclosure timeline with you. Please give us reasonable time before
  public disclosure.

## Secure defaults (non-negotiable)

- Kill switch **armed by default**; no direct fallback.
- Proxy mode: DHT, PEX, LSD, UPnP/NAT-PMP, incoming connections, and UDP
  trackers are disabled unless the proxy explicitly supports UDP associate and
  the user opts in.
- TLS certificate and hostname verification enabled for HTTPS trackers; no
  option to disable verification in release builds.
- Peer IDs randomized per session; generic/blank user agent; randomizable port.
- No MAC address enumeration anywhere; no IP in logs by default (hashed/truncated).
- No telemetry, analytics, or unsolicited network calls.
- Downloaded files are never opened or executed automatically; executable
  extensions produce a warning.
- All file writes confined to the chosen save root, with path sanitization.
- Local state in per-user app-data with restrictive permissions; optional
  encryption of resume data at rest.

## Build hardening (CI enforced)

- GCC/Clang: `-Wall -Wextra -Wpedantic -Werror -fstack-protector-strong
  -D_FORTIFY_SOURCE=3 -fPIE -pie -Wl,-z,relro,-z,now`
- MSVC: `/W4 /WX /guard:cf /DYNAMICBASE /NXCOMPAT /GS`
- ASan + UBSan + TSan builds run in CI; libFuzzer targets for all parsers.
- Dependencies pinned via vcpkg baseline; no unreviewed dependency updates.
- Least privilege: no admin rights required at runtime; installer requests
  elevation only for machine-wide install / file associations.

## Release gates

1. All unit, integration, leak, and fuzz tests green.
2. Sanitizer builds clean.
3. Signing certificates configured (Windows Authenticode, macOS notarization).
4. Threat model and privacy-limit docs reviewed against the actual release.
5. Independent security review before declaring 1.0 stable.
