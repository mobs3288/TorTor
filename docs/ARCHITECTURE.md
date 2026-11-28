# TorTor architecture

## 1. Principles

1. **One egress path.** No code path may create a socket or resolve a hostname
   except through `net::NetContext`. This is enforced by review + a unit test
   that scans for forbidden socket APIs outside `net/` (see M10).
2. **Fail closed.** If the chosen proxy or bound interface is unavailable, the
   kill switch pauses every torrent and closes every socket. There is no
   "fall back to direct" branch anywhere.
3. **Single-threaded mutable engine state.** All torrent/session state lives on
   one `asio::io_context` thread. Cross-thread interaction is by copied
   commands in and immutable snapshots out.
4. **Hostile input by default.** Every parser is bounded (bytes, depth, count,
   integer width) before it allocates.
5. **RAII everywhere.** No raw owning pointers, no manual `new`/`delete`,
   `std::span` for all byte views, `gsl::owner` not used at all.
6. **Privacy features are structural, not settings-only.** When proxy mode is
   on, DHT/PEX/LSD/UPnP/incoming/UDP-trackers are compiled-in but unreachable
   unless the proxy explicitly supports UDP associate and the user opts in.

## 2. System context

```
        ┌────────────┐        drag&drop / dialogs        ┌────────────────────┐
        │   User     │───────────────────────────────────>│  Qt 6 GUI process  │
        └────────────┘                                    │  (UI thread)       │
                                                          └─────────┬──────────┘
                                                                    │
                             MPSC command queue  ───────────────────┤
                             immutable snapshots   <────────────────┤
                                                                    │
        ┌───────────────────────────────────────────────────────────▼──────────┐
        │                    engine::Session                                   │
        │  one asio::io_context thread; owns TorrentHandler objects            │
        └───────────┬──────────────┬──────────────┬───────────────┬────────────┘
                    │              │              │               │
              tracker::        peer::          piece::        storage::
              TrackerClient    PeerManager     PieceManager   Storage
                    │              │              │               │
                    └──────────────┴──────┬───────┴───────────────┘
                                           │
                          ┌────────────────▼────────────────┐
                          │        net::NetContext          │
                          │  SOCKS5 · TLS · bind · kill     │
                          └────────────────┬────────────────┘
                                           │
                            proxy / VPN adapter (only egress)
```

## 3. Module diagram

```
┌────────────────────────────────────────────────────────────────────────────────┐
│ ui/                                                                            │
│  MainWindow · TorrentListModel · DetailPane · AddTorrentDialog · SettingsDialog│
│  FolderPicker · TrayIcon · PrivacyStatusBar · SpeedGraph · LeakTestDialog      │
│  (Qt main/UI thread only; never touches engine state directly)                 │
└───────────────────────────────┬────────────────────────────────────────────────┘
                                │  commands in / snapshots out
┌───────────────────────────────▼────────────────────────────────────────────────┐
│ engine/                                                                        │
│  Session · TorrentHandler · Scheduler(QueueManager) · RateLimiter              │
│  SeedingRules · PeerScorer · WebSeedManager · ResumeManager                    │
│  (single asio thread; the ONLY owner of mutable torrent state)                 │
└──┬──────────┬──────────┬──────────┬──────────┬──────────┬──────────┬───────────┘
   │          │          │          │          │          │          │
┌──▼───┐  ┌───▼────┐ ┌───▼────┐ ┌───▼───┐ ┌────▼────┐ ┌───▼────┐ ┌──▼───────┐
│bencode│ │metainfo│ │tracker │ │ peer  │ │ piece   │ │storage │ │ crypto   │
│Value  │ │Torrent │ │HTTP    │ │Wire   │ │Rarest  │ │Files   │ │SHA1/256  │
│codec  │ │Meta    │ │UDP     │ │MSE/PE │ │Endgame │ │Cache   │ │MSE RC4   │
│limits │ │paths   │ │compact │ │FastExt│ │Verify  │ │Prealloc│ │TLS verify│
└───────┘ └────────┘ └────────┘ └───────┘ └────────┘ └────────┘ └──────────┘
                                    │
┌───────────────────────────────────▼────────────────────────────────────────────┐
│ net/  — the only module allowed to open sockets or resolve DNS                │
│  NetContext · Socks5Connector · DnsOverSocks · InterfaceBinder · KillSwitch    │
│  TlsContext(cert verify) · UdpAssociateProbe · LeakSelfTest · IpFilter         │
└────────────────────────────────────────────────────────────────────────────────┘
```

Dependency direction is strictly downward: `ui → engine → {bencode, metainfo,
tracker, peer, piece, storage, crypto} → net`. Lower layers never call upward;
they report through `std::function` continuations posted onto the engine thread.

## 4. Directory layout

```
TorTor/
├── CMakeLists.txt                  # top-level; presets in CMakePresets.json
├── vcpkg.json                      # asio, qt6-base, openssl, spdlog, sqlite3, gtest
├── cmake/                          # toolchains, sanitizer presets,CPack
├── src/
│   ├── common/                     # ByteSpan, Result<T,E>, Bounded, logging
│   ├── bencode/                    # value.hpp, decode.hpp/.cpp, encode.hpp
│   ├── metainfo/                   # torrent_meta, path_sanitize, magnet, infohash
│   ├── crypto/                     # sha1, sha256, mse, tls_context
│   ├── net/                        # socks5, dns, binder, kill_switch, leak_test,
│   │                               # tls, ip_filter, net_context, tcp_socket, udp_socket
│   ├── tracker/                    # http_tracker, udp_tracker, response, announce
│   ├── peer/                       # wire protocol, session, handshake, fast_ext,
│   │                               # mse handshake, scoring, ip_filter hooks
│   ├── piece/                      # piece_manager, request_pipeline, endgame,
│   │                               # rarity, verifier, webseed (M5b)
│   ├── storage/                    # storage, file_entry, disk_pool, cache,
│   │                               # preallocate, async io (uring/IOCP)
│   ├── engine/                     # session, torrent, scheduler, rate_limiter,
│   │                               # seeding_rules, resume, commands, snapshots
│   ├── ui/                         # main_window, models, dialogs, tray, settings
│   └── main.cpp
├── tests/
│   ├── unit/                       # one _test.cpp per module
│   ├── fuzz/                       # libFuzzer targets (M10)
│   └── integration/                # docker-compose local tracker + seeder
├── benchmark/                      # repeatable swarm harness (M5b)
├── installer/                      # NSIS/WiX, AppImage/deb, dmg scripts
├── docs/                           # this directory
└── .github/workflows/              # CI: build, test, sanitizers, fuzz, package
```

## 5. Thread model — who owns what

| State / work | Thread | Rule |
| --- | --- | --- |
| Session + all `TorrentHandler` fields, peer state machines, request windows, scoring | **one Asio thread** | Single-threaded by design; no mutex needed inside engine |
| Qt widgets, models, dialogs | **UI thread** | Talks to engine only via `Session::post(Command)` and consumes immutable `Snapshot`s |
| SHA-1/SHA-256 hashing, read/write syscalls, coalescing | **disk worker pool** (N = hw_concurrency, capped) | Workers get `std::span<const byte>` copies or owned buffers; never touch engine objects |
| Web-seed HTTP range requests | **engine Asio thread** (async sockets) | Same rate limiter as peers |
| Settings / resume persistence | **UI → commands**, written by a single serialized `Persistence` task on engine thread | Never two writers |
| Watch folders | **engine thread** via `asio::steady_timer` polling (portable) + OS notification where available | Adds torrents by posting commands |
| Logging | **async spdlog thread pool** | IP redaction applied before the log call |

Synchronization primitives: one MPSC command queue (mutex + deque, drained by
engine), and `std::shared_ptr<const Snapshot>` published atomically for the UI.
No locks are held across `asio` handlers. There are no thread-per-peer threads.

## 6. Key interfaces (declarations we will implement)

```cpp
// common/result.hpp
namespace common {
using ByteSpan = std::span<const std::uint8_t>;
using MutByteSpan = std::span<std::uint8_t>;

template<class T, class E> class Result {           // expected-like, no exceptions for parse errors
public:
  bool ok() const noexcept;
  T& value(); const T& value() const;
  E& error(); const E& error() const;
private:
  std::variant<T, E> storage_;
};

struct ParseError { enum class Code { TooLarge, BadDepth, BadType, Overflow, Truncated, BadValue } code; std::size_t offset; };

// Hard caps shared by every parser.
struct Limits {
  std::size_t max_bytes      = 64 * 1024 * 1024;   // metadata / tracker response cap
  std::size_t max_depth      = 32;                 // bencode nesting
  std::size_t max_items      = 1'000'000;          // bencode list/dict entries
  std::size_t max_str_len    = 16 * 1024 * 1024;
};
}

// bencode/value.hpp
namespace bencode {
struct Value {
  enum class Kind { Int, Str, List, Dict };
  Kind kind;
  std::int64_t integer{};
  std::string str;
  std::vector<Value> list;
  std::vector<std::pair<std::string, Value>> dict; // sorted keys, canonical re-encode
};
Result<Value, common::ParseError> decode(common::ByteSpan data, const common::Limits&);
std::string encode(const Value&);                   // deterministic/canonical ordering
std::string canonicalInfoDict(common::ByteSpan rawInfoDict); // for info-hash
}

// metainfo/torrent_meta.hpp
namespace metainfo {
struct FileEntry { std::vector<std::string> path; std::uint64_t length; std::optional<std::string> sha256; };
struct TorrentMeta {
  std::string name;
  std::uint64_t pieceLength{};
  std::vector<std::string> pieceHashes;             // 20-byte SHA-1 each
  std::vector<FileEntry> files;                     // one entry for single-file
  std::vector<std::string> trackers;                // tiered
  std::vector<std::vector<std::string>> urlSeeds;   // BEP 19 / BEP 17
  std::optional<std::string> infoHashV1;            // 20 raw bytes
  std::optional<std::string> infoHashV2;            // 32 raw bytes, when v2 fields present
  bool privateTorrent{};
};
Result<TorrentMeta, common::ParseError> parse(common::ByteSpan torrentBytes, const common::Limits&);
Result<TorrentMeta, common::ParseError> parseInfoDict(common::ByteSpan rawInfo, const common::Limits&);
}

// metainfo/path_sanitize.hpp
namespace metainfo {
struct SafePath { std::vector<std::string> components; }; // relative to save root only
Result<SafePath, common::ParseError> sanitizePath(
   const std::vector<std::string>& raw, std::string_view saveRoot);
// Rejects: "..", ".", absolute, drive letters, UNC, reserved names (CON, NUL, ...),
// trailing dots/spaces, symlink escape (verified at open time with O_NOFOLLOW-ish checks).
std::filesystem::path resolveUnderRoot(const SafePath&, const std::filesystem::path& root);
}

// net/net_context.hpp  — all sockets originate here
namespace net {
enum class EgressKind { DirectBoundInterface, Socks5 };
struct ProxyConfig { std::string host; std::uint16_t port{}; std::string user, pass; bool udpAssociate{}; };
struct NetStatus { bool egressUp{}; bool killSwitchArmed{}; bool encryptionAvailable{}; std::string displayName; };

class NetContext {
public:
  explicit NetContext(asio::io_context&);
  // Resolves through SOCKS5 (Tor-style remote DNS) or via the bound interface's resolver;
  // never calls the system resolver when a proxy is configured.
  asio::awaitable<Result<asio::ip::tcp::endpoint, NetError>> resolve(std::string_view host, std::uint16_t port);
  asio::awaitable<Result<TcpStream, NetError>> connect(std::string_view host, std::uint16_t port);
  asio::awaitable<Result<UdpStream, NetError>> connectUdp(std::string_view host, std::uint16_t port);
  void bindInterface(std::string_view ifaceName);   // sets socket option / bind before connect
  void armKillSwitch(KillSwitch&);
  NetStatus status() const noexcept;
};

class KillSwitch {
public:
  void watch(NetContext&, std::function<void()> onTrip);
  void trip(std::string_view reason);               // pauses all torrents, closes all sockets
  bool armed() const noexcept;
};
}

// tracker/tracker_client.hpp
namespace tracker {
struct AnnounceRequest {
  std::string infoHash;           // raw 20 bytes
  std::string peerId;             // random per session
  std::uint64_t downloaded{}, uploaded{}, left{};
  std::uint16_t port{};           // randomized listen port
  enum class Event { None, Started, Stopped, Completed } event{};
  std::string key;                // random per session, never hostname/user
};
struct PeerEndpoint { std::string ip; std::uint16_t port{}; };
struct AnnounceResult { std::vector<PeerEndpoint> peers; std::optional<std::uint32_t> interval; std::string failure; };
class TrackerClient {
public:
  asio::awaitable<AnnounceResult> announce(const std::string& url, const AnnounceRequest&, net::NetContext&);
};
}

// peer/wire.hpp
namespace peer {
enum class MessageId : std::uint8_t { Choke=0, Unchoke=1, Interested=2, NotInterested=3,
  Have=4, Bitfield=5, Request=6, Piece=7, Cancel=8, Port=9, Extension=20, KeepAlive=0xFF };
struct Message { MessageId id; std::uint32_t index{}, begin{}, length{}; std::string payload; };
Result<Message, common::ParseError> parseMessage(common::ByteSpan frame, const common::Limits&);
std::string makeHandshake(std::string_view infoHash, std::string_view peerId, bool mse);
}

// piece/piece_manager.hpp
namespace piece {
struct BlockReq { std::uint32_t piece{}, offset{}, length{}; };
class PieceManager {
public:
  void onHave(std::size_t peer, std::uint32_t piece);
  void onBitfield(std::size_t peer, common::ByteSpan bits);
  std::vector<BlockReq> nextRequests(std::size_t peer, std::size_t window); // adaptive BDP window
  asio::awaitable<void> verifyAsync(std::uint32_t piece, common::ByteSpan data, bool fromWebSeed);
  void markEndgame(std::uint32_t piece);
};
}

// storage/storage.hpp
namespace storage {
enum class Preallocation { None, Sparse, Full };
class Storage {
public:
  asio::awaitable<Result<void, StorageError>> ensureFolder(const std::filesystem::path&);
  asio::awaitable<Result<void, StorageError>> writePiece(std::uint32_t piece, common::ByteSpan data);
  asio::awaitable<Result<std::string, StorageError>> readPiece(std::uint32_t piece);
  asio::awaitable<Result<void, StorageError>> flush();
};
class DiskPool { /* N worker threads; hashing + read/write coalescing */ };
}

// engine/session.hpp — the thread-safe boundary
namespace engine {
struct Command { enum class Kind { Add, Remove, Pause, Resume, Recheck, ForceStart,
  SetPriority, SetLocation, SetLimits, SetProxy, TripKillSwitch, … } kind; std::string torrentId; std::string payloadJson; };
struct TorrentSnapshot { std::string id, name; std::uint64_t size{}, downloaded{}, uploaded{};
  double progress{}, ratio{}, downSpeed{}, upSpeed{}; int peers{}, etaSeconds{}; std::string status; };
struct Snapshot { std::vector<TorrentSnapshot> torrents; net::NetStatus net; std::uint64_t totalDown{}, totalUp{}; };

class Session {
public:
  explicit Session(asio::io_context& io);
  void post(Command);                                  // any thread → engine thread
  std::shared_ptr<const Snapshot> snapshot() const noexcept; // engine → UI, immutable
  void run();                                          // blocks on io.run() (called once)
};
}
```

## 7. Data flows

### 7.1 Adding a torrent (UI → engine)
1. UI parses/validates locally with `metainfo::parse` to show file list, then sends
   `Command::Add{ bytes, chosenSavePath, selectedFiles, startPaused }`.
2. Engine re-validates (never trusts UI), sanitizes every path, checks folder
   exists/writable and free space, preallocates, creates `TorrentHandler`.
3. Engine picks a random peer ID and randomized listen port, builds `AnnounceRequest`.
4. Snapshot published → UI shows the row in "Queued"/"Paused".

### 7.2 Downloading one piece
1. Tracker/PEX gives peers → `PeerManager` connects **only via `NetContext::connect`**.
2. Handshake (+ optional MSE), Fast Extension bitfield, choke/interested exchange.
3. `PieceManager` picks pieces rarest-first with a randomized first piece, sized by
   adaptive BDP window; requests pipelined; endgame duplicates across peers once
   few pieces remain.
4. Each completed piece is hashed on the disk worker pool; bad piece → ban peer,
   re-request. Verified pieces are written through the coalescing cache.
5. Seeding: tit-for-tat + periodic optimistic unchoke; token-bucket rate limiter.

### 7.3 Tracker announce
`TrackerClient` builds a compact request, calls `NetContext` (remote DNS through
SOCKS5, TLS with cert verification for HTTPS). UDP announces are refused when
proxy lacks UDP associate. Response parsed with strict caps; peers filtered by
IP filter and per-IP connection limits.

### 7.4 Kill switch trip
`KillSwitch::watch` monitors (a) SOCKS5 TCP probe, (b) bound-interface carrier/
address changes, (c) periodic connectivity check. On trip: cancel all pending
connects, close all sockets in `NetContext`, pause all torrents, set `NetStatus`
to "kill switch tripped", and refuse any new connection until manually rearmed.
**No direct fallback exists in code.**

## 8. Performance architecture

- **Adaptive pipelining:** each peer's in-flight window = clamp(BDP / pieceBlockSize,
  4, 256), BDP measured from rolling RTT and delivered throughput; shrinks on loss.
- **BEP 6 Fast Extension:** `HaveAll`/`HaveNone`/`SuggestPiece`/`RejectRequest`/`AllowedFast`.
- **Rarest-first** with random first piece; peer scoring prefers fast uploaders,
  drops persistently slow ones.
- **Web seeds (M5b):** BEP 19 + BEP 17, 1–8 parallel ranged connections per URL,
  through proxy; every piece hashed regardless of source.
- **Disk (M5b):** preallocation (none/sparse/full), write cache coalesces blocks to
  full pieces, hashing on worker pool, io_uring Linux / IOCP Windows.
- **Connection caps:** 200 global / 50 per torrent defaults; automatic back-off on
  `EMFILE`/`ENFILE`.
- **uTP (M5b, optional):** only when not on a proxy that blocks UDP.
- **Speed modes:** Maximum privacy (proxy-only, DHT/PEX/uTP off), Balanced,
  Maximum speed (VPN bind required;Discovery on). UI lists exactly what each mode disables.

## 9. Build decisions

- **Qt Widgets, not QML.** The app is table/detail/form-heavy with native folder
  dialogs, a system tray, and complex context menus — all first-class in Widgets.
  QML would require a larger C++ bridge for native dialogs and tray integration,
  and would complicate the "no UI-thread disk access" rule. Widgets gives better
  HiDPI and keyboard-navigation behaviour out of the box for this use case.
- **CMake + vcpkg**, presets for Debug/Release/ASan/UBSan/TSan, `-Wall -Wextra
  -Werror`, stack protector, FORTIFY_SOURCE, PIE/ASLR, DEP, CFG (MSVC).
- **Asio** standalone (no Boost) for coroutines; **OpenSSL 3** for TLS + SHA;
  **spdlog** async + IP-redacting formatter; **SQLite** for state; **GTest**.

## 10. Testing strategy

- Unit tests per module (M1–M10), including rate-limiter accuracy/fairness and
  seeding-rule tests (M5c).
- Integration: Docker local tracker (opentracker) + seeder swarm; legally
  distributable Linux ISO torrent only.
- Leak test: CI packet capture asserts zero packets outside the proxy/VPN
  interface, including DNS. Test fails if any direct packet is observed.
- Fuzz targets (M10): bencode, .torrent, peer messages, tracker responses, magnet.
- Benchmark (M5b): repeatable swarm with simulated latency/loss (tc/netem).
