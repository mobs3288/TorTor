# What TorTor does — and does not — protect

Read this before relying on the client for anything sensitive.

## What it does

- Forces peer, tracker, web-seed, and DNS traffic through **one** egress path:
  a SOCKS5 proxy (with remote/hostname DNS resolution) or a specifically bound
  VPN network interface.
- **Fails closed.** If that path drops, a kill switch pauses torrents and closes
  sockets. There is no automatic direct-connection fallback.
- Disables features that bypass the egress path when a proxy is used: DHT, PEX,
  LSD, UPnP/NAT-PMP, incoming connections, and UDP trackers without verified
  UDP associate.
- Removes common identifiers: random peer ID each session, generic/blank user
  agent, randomizable listen port, no hostname or username in outgoing data.
- Does not log or store your real IP or MAC address, and never enumerates MAC
  addresses. Peer IPs are hashed/truncated in logs.
- Has no telemetry, analytics, update pings, or hidden network calls.

## What it does **not** do

1. **It is not an anonymity tool against a determined adversary.** A proxy or
   VPN operator sees your traffic and the exit IP. Your ISP sees that you
   connect to a proxy/VPN (though not, typically, the torrent contents). A
   global passive adversary can correlate timing and swarm membership.
2. **Peers still see an IP.** They see the proxy/VPN exit IP, not your real one —
   but that IP is visible to everyone in the swarm and can be logged.
3. **Tor is not suitable for BitTorrent.** Tor exits commonly block P2P ports,
   and long-lived BitTorrent connections undermine Tor's circuit model. TorTor
   supports SOCKS5 generally but does not recommend Tor.
4. **MSE/PE is obfuscation, not encryption.** It uses RC4 and is vulnerable to
   active attackers. Its purpose is to defeat simple ISP DPI signature matching,
   not to provide confidentiality or authentication.
5. **Traffic volume/timing is observable.** Even obfuscated traffic has a shape.
   The kill switch and proxy do not hide *when* you are online or how much you
   transfer.
6. **Web seeds and trackers see the egress IP.** They are separate services and
   may log requests. All are routed through the same egress path.
7. **It cannot protect data you choose to share.** Torrent contents are public
   to the swarm by definition. Honor copyright and local law.

## Recommended setup for maximum privacy

- Use Speed mode **Maximum privacy**: SOCKS5 proxy with remote DNS, kill switch
  armed, DHT/PEX/LSD/uTP off, incoming connections off.
- Alternatively use VPN interface binding with the kill switch armed and verify
  with **Run leak test** before downloading.
- Never disable the kill switch except in a trusted, isolated lab environment.
- Use per-torrent labels and avoid revealing personal information in torrent
  names or save paths that appear in resume data.

## Honest summary

TorTor meaningfully reduces accidental leakage (DNS leaks, IP-in-logs,
fingerprinting, kill-switch gaps) and makes casual ISP identification of your
torrenting much harder. It does **not** make you anonymous. If your threat
model includes a targeted investigation, this client alone is not sufficient.
