# UI wireframes (Qt 6 Widgets)

Chosen toolkit: **Widgets** — justified in `ARCHITECTURE.md` §9. ASCII layouts
below. Dark/light themes follow the system; HiDPI via Qt's high-DPI scaling.

## 1. Main window

```
┌──────────────────────────────────────────────────────────────────────────────────┐
│ TorTor    [+ Add torrent] [⚙ Settings] [🛡 Leak test]          [_][□][×]        │
├──────────────┬───────────────────────────────────────────────────────────────────┤
│ SIDEBAR      │ TOOLBAR: [Search............] [All ▾] [Category ▾] [Sort: ▾]      │
│              ├───────────────────────────────────────────────────────────────────┤
│ Status       │ Name        │Size │Done│Status │↓Speed│↑Speed│Peers│ETA│Ratio   │
│  All (12)    │ ubuntu.iso  │2.6G │84% │Seeding│ 0    │ 310K │ 14  │ - │1.42    │
│  Downloading │ debian.iso  │ 640M│100%│Done   │ 1.2M │ 88K  │ 22  │ - │0.91    │
│  Seeding (4) │ ...         │     │    │       │      │      │     │   │        │
│  Paused (2)  │             │     │    │       │      │      │     │   │        │
│  Stopped     │             │     │    │       │      │      │     │   │        │
│  Errors      │             │     │    │       │      │      │     │   │        │
│              ├───────────────────────────────────────────────────────────────────┤
│ Categories   │ DETAIL PANE                                                       │
│  Linux       │ ┌────────┬────────┬────────┬─────────┬──────────┐                 │
│  Docs        │ │General │ Files  │ Peers  │ Trackers│Speed     │                 │
│  Other       │ └────────┴────────┴────────┴─────────┴──────────┘                 │
│              │  Name / infohash / save path / sizes / dates / ratio              │
│  [+ label]   │  [Open folder] [Set location] [Force start] [Recheck]              │
│              │                                                                   │
├──────────────┴───────────────────────────────────────────────────────────────────┤
│ 🛡 Privacy: SOCKS5 connected • Kill switch ARMED • MSE on • DHT off   ↓ 1.2M ↑398K│
└──────────────────────────────────────────────────────────────────────────────────┘
```

Right-click torrent row context menu:
`Pause/Resume · Force start · Recheck · Set download location… · Move to category ▸
 · Copy magnet · Set priority ▸ · Remove (keep data) · Remove + data · Open folder`

## 2. Add torrent dialog

```
┌──────────────────────────────────────────────────────────────────────────┐
│ Add torrent                                                    [?][×]    │
├──────────────────────────────────────────────────────────────────────────┤
│  ( ) .torrent file   [Browse…  D:\Downloads\ubuntu-24.04.torrent]        │
│  ( ) Magnet link     [magnet:?xt=urn:btih:...                        ]   │
├──────────────────────────────────────────────────────────────────────────┤
│  Save to:  [D:\Torrents\Linux                ] [Browse…] ▾ (recent/fav)  │
│  Incomplete folder: [D:\Torrents\incomplete  ] [Browse…] [Use same ▢]    │
│  Category: [Linux ▾]   [x] Start paused                                  │
├──────────────────────────────────────────────────────────────────────────┤
│  Files                                                                  │
│  ☑ ubuntu-24.04-desktop-amd64.iso   2.6 GiB   [Normal ▾]                 │
│  ☐ checksum.txt                     128 B     [Skip   ▾]                 │
│  Free space on target: 412 GiB    ⚠ 1 file has executable extension      │
├──────────────────────────────────────────────────────────────────────────┤
│                                        [Cancel]  [Add torrent]           │
└──────────────────────────────────────────────────────────────────────────┘
```

Drag-and-drop onto main window opens this dialog pre-filled (`.torrent` file or
`magnet:` URI). Registered as handler for `.torrent` and `magnet:`.

## 3. Settings dialog (tabs)

```
┌──────────────────────────────────────────────────────────────────────────────┐
│ Settings                                                          [×]        │
├──────────┬───────────────────────────────────────────────────────────────────┤
│Connection│ Speed mode: (•) Maximum privacy  ( ) Balanced  ( ) Maximum speed │
│Privacy   │  → disables: DHT, PEX, LSD, uTP, incoming; requires VPN bind       │
│Speed     │ Proxy: [SOCKS5 ▾] host[127.0.0.1] port[1080] user[  ] pass[     ]│
│Folders   │  [✓] Remote DNS through proxy   [✓] Kill switch (armed by default)│
│Behavior  │ Bind interface: [VPN adapter ▾]   Port: [randomize ▾] [ 49152 ]   │
│Appearance│  [✓] Protocol encryption (MSE/PE)  [Test connection] [Run leak test]│
├──────────┤                                                                   │
│ Privacy  │ [✓] Hash/redact peer IPs in logs   [✓] No MAC enumeration          │
│          │ [ ] Allow UDP trackers (requires UDP associate)                    │
│          │ [ ] Encrypt resume data at rest   IP filter [Browse…]              │
├──────────┤                                                                   │
│ Speed    │ Global ↓ [ 2000 ] KiB/s  ↑ [ 500 ] KiB/s  [✓] Alternative limits   │
│          │ Schedule: weekdays 09:00–17:00 ↓[ 300 ] ↑[ 100 ]  [Add rule]       │
├──────────┤                                                                   │
│ Folders  │ Default download [D:\Torrents] [Browse…]  Recent ▾  Favorites ★    │
│          │ Incomplete [D:\Torrents\incomplete]  Move completed [        ]     │
│          │ Watch folders: [+ Add] [D:\watch] [×]   Per-category defaults ▾    │
├──────────┤                                                                   │
│ Behavior │ Queue: max active [5] downloads / [3] seeds / [10] total           │
│          │ Seeding: stop at ratio [1.5] / after [ 0 ] min / inactive [ ]       │
│          │ Action when reached [Pause ▾]   [✓] Stop seeding after completion  │
└──────────┴───────────────────────────────────────────────────────────────────┘
```

## 4. Tray / privacy status

    Tray icon: green shield = egress healthy + kill switch armed
               amber = kill switch tripped / proxy down (torrents paused)
               menu: Show window · Pause all · Resume all · Run leak test · Quit

    Status bar (always visible):
    🛡 SOCKS5 connected · Kill switch ARMED · MSE on · DHT/PEX off · ↓1.2M ↑398K
