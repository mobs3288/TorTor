<p align="center">
  <img src="assets/tortor-emblem.png" alt="TorTor" width="96" height="96">
</p>

<h1 align="center">TorTor</h1>

<p align="center"><strong>A small, open-source BitTorrent client for Windows, built from scratch for learning.</strong></p>

TorTor downloads and shares torrents while keeping your network activity inside
one connection you control: a SOCKS5 proxy or your normal connection. There is no
analytics, no advertising, no update pings, and no automatic opening of downloaded
files. The BitTorrent protocol is implemented from scratch — TorTor does not use
libtorrent.

## About this project

TorTor is a **learning and experimentation project**, written literally from
scratch in C++/Qt — not a fork of any other client and not based on libtorrent.
It is open source (MIT) and free to use, modify, and share, including in your own
forks. It was built to explore the BitTorrent protocol and privacy-focused
networking. It is **not a finished product** and not a drop-in replacement for
mature clients such as qBittorrent.

What that means in practice:

- **Incomplete by design:** no DHT, PEX, LSD, uTP, MSE/PE, web seeds, or magnet
  metadata exchange. Piece selection is sequential and some settings are
  placeholders rather than working features.
- **Security is a work in progress:** see
  [SECURITY_FINDINGS.md](docs/SECURITY_FINDINGS.md). Several issues have been fixed,
  but not all fixes have automated regression tests or independent validation.
- **No anonymity guarantee:** a proxy or VPN hides your IP from trackers and peers,
  but your proxy/VPN operator can still see your traffic. Read
  [What TorTor does and does not protect](docs/PRIVACY_LIMITS.md).

If you just want to download torrents safely, use a mature, actively maintained
client. If you want to read, learn from, or experiment with a small from-scratch
client, you are welcome to use TorTor — contributions and forks are encouraged.

---

## Install on Windows

### Installer (recommended)

1. Download `TorTor-0.2.11-setup.exe` from the release page.
2. Run it. It installs into `%LOCALAPPDATA%\TorTor\v0.2.11` — **no administrator rights required**.
   Your torrent list and settings live in `%LOCALAPPDATA%\TorTorData`, outside the install
   folder, so updating (or uninstalling) never deletes your history.
3. Pick **Update** (recommended — keeps your torrents and settings), **Fresh install**
   (clears history and settings too), or **Uninstall**. The installer closes any
   running TorTor first so files cannot be left locked or missing.
4. Choose whether to add a desktop shortcut. `.torrent` files and `magnet:` links are
   automatically associated with TorTor.
5. Launch TorTor from the Start Menu or desktop.

> The current build is not code-signed, so Windows SmartScreen may show a warning on
> first run. Verify the published SHA‑256 checksum before proceeding.

### Portable (no installation)

1. Download `TorTor-0.2.11-portable.zip`.
2. Extract it anywhere (a USB drive works).
3. Run `tortor.exe` inside the folder.

The portable version keeps its settings next to the executable. Both versions use
the same UI and features.

---

## Getting started

### Add a torrent

- Click **+ Add torrent** (or press `Ctrl+O`), then choose either a `.torrent` file or
  paste a `magnet:` link.
- Pick a save folder with **Browse…**. The free space on that drive is shown.
- By default, each torrent gets its own folder named after the torrent:
  `Downloads\<torrent name>\...`. You can turn this off in **Settings → Folders**.
- Check **Start paused** if you want to inspect the file list before downloading.
- You can also drag a `.torrent` file or a `magnet:` link onto the main window.

### Use the Demo button

**Demo** adds a simulated torrent with no network traffic. Use it to explore the UI,
progress bar, detail tabs, and colors safely.

### Daily use

- **Pause / Resume** toggles a selected torrent. Double-clicking a row does the same.
- **Stop seeding** stops a completed torrent and moves it to the Stopped filter.
- Right-click a torrent for Force start, Recheck, Set download location, Open folder,
  Move up/down in the queue, and Remove (with or without deleting data).
- The sidebar filters by status and category; the search box and column headers sort
  and narrow the list. Double-click a column header to fit it to its contents.
- **Details** in the toolbar collapses the bottom panel.
- **Light / Dark** switches theme instantly.

### Folders

- In **Settings → Folders** you can set an *incomplete downloads* folder, a *move
  completed* folder, and *watch folders* that automatically add new `.torrent` files.
- If a save folder disappears (for example an unplugged drive), that torrent is paused
  and shows **Folder missing**. It resumes when the folder is available again.

---

## Privacy and security

TorTor is built around fail-closed networking:

- **Proxy-first:** when SOCKS5 is enabled, tracker and peer traffic goes through the
  proxy; DNS for UDP trackers is resolved before connecting and private/loopback
  destinations are blocked by default.
- **Kill switch:** if the proxy cannot be verified, torrents are paused and sockets
  are closed. The status bar always shows the current protection state.
- **Identity hygiene:** a fresh random peer ID every session; no telemetry.
- **Local data:** settings and resume data stay in `%LOCALAPPDATA%\TorTorData`. Proxy
  credentials are protected with Windows DPAPI, not stored as plain text.

**Important:** TorTor does not make you anonymous. Your proxy/VPN operator and other
peers can still see the exit IP. Tor is not suitable for BitTorrent. Because this is
a learning project, the fail-closed behaviour is still being validated — see
[SECURITY_FINDINGS.md](docs/SECURITY_FINDINGS.md) before relying on the kill switch. Read
[What TorTor does and does not protect](docs/PRIVACY_LIMITS.md) for the full picture.

Run **Leak test** in the toolbar for a quick self-check. For a definitive check, use
a packet capture while a torrent is active.

---

## Shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl+O` | Add torrent |
| `Space` | Pause / resume selected torrent |
| `Delete` | Remove selected torrent |
| Double-click a row | Pause / resume |

---

## Troubleshooting

| Symptom | What to do |
| --- | --- |
| Speed shows 0 briefly | Normal while peers connect; wait a few seconds. The displayed speed is a 6-second average. |
| Stuck at 99.9% | The last piece is still finishing. It becomes 100% and **Seeding** only when every byte is verified. |
| Upload is 0 | Upload starts only after a torrent completes and a connected peer requests pieces. |
| Kill switch tripped | Check your proxy/VPN, then re-arm it in Settings. TorTor will not fall back to a direct connection. |
| Folder missing | Reconnect the drive or set a new download location via the context menu. |
| Tracker timeout | TorTor automatically moves to the next tracker; no action needed. |
| SmartScreen warning | Verify the SHA‑256 checksum, then choose “More info → Run anyway”. |

Only download and share content you are legally allowed to distribute, such as Linux
ISO images and other freely licensed material.

---

## Documentation for advanced users

- [Privacy limits](docs/PRIVACY_LIMITS.md)
- [Threat model](docs/THREAT_MODEL.md)
- [Security policy and vulnerability reporting](docs/SECURITY.md)
- [Security findings and audit status](docs/SECURITY_FINDINGS.md)
- [Roadmap to parity](docs/PARITY_PLAN.md) — phased plan for closing the feature gap, still from scratch
- [Architecture](docs/ARCHITECTURE.md) and [milestone plan](docs/MILESTONES.md) — these describe the long-term design; not all of it is implemented yet
- [Building from source](docs/BUILDING.md)

## License

TorTor is licensed under the **MIT License** — see [LICENSE](LICENSE). You are free
to use it, study it, modify it, and redistribute it, including in your own forks.
Qt and other components carry their own licenses; see
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
