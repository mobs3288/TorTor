#include "engine/engine.hpp"

#include "bencode/decode.hpp"
#include "common/result.hpp"
#include "crypto/sha1.hpp"
#include "crypto/win_secret.hpp"
#include "metainfo/path_sanitize.hpp"
#include "metainfo/torrent_meta.hpp"
#include "net/identity.hpp"
#include "net/policy.hpp"
#include "storage/file_map.hpp"
#include "storage/safe_file.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QHostInfo>
#include <QMap>
#include <QSet>
#include <QJsonDocument>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkDatagram>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QUdpSocket>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
#include <QTcpSocket>
#include <QUrl>
#include <QUrlQuery>
#include <QVariant>

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <limits>
#include <utility>
#include <vector>

namespace {

// Qt may report IPv4 peers as IPv4-mapped IPv6 on dual-stack sockets.
QString normalizedHost(const QHostAddress& address) {
    QString text = address.toString();
    if (text.startsWith(QStringLiteral("::ffff:"))) text.remove(0, 7);
    return text;
}

// Older saved entries may contain the torrent-name folder appended repeatedly.
QString stripTorrentSubfolder(const QString& path, const QString& name) {
    if (name.isEmpty()) return path;
    const QString normalized = QDir::fromNativeSeparators(path);
    QStringList parts = normalized.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    while (!parts.isEmpty() && parts.last() == name) parts.removeLast();
    const bool absolute = normalized.startsWith(QLatin1Char('/')) ||
                          (parts.size() > 0 && parts.first().endsWith(QLatin1Char(':')));
    const QString joined = parts.join(QLatin1Char('/'));
    return absolute ? QLatin1Char('/') + joined : joined;
}

using tortor::common::ByteSpan;
using tortor::common::Limits;

ByteSpan toSpan(const QByteArray& bytes) {
    return {reinterpret_cast<const std::uint8_t*>(bytes.constData()),
            static_cast<std::size_t>(bytes.size())};
}

QString hexOf(const QByteArray& bytes) {
    return QString::fromLatin1(bytes.toHex());
}

} // namespace

// Minimal BEP 15 UDP tracker client. One instance per announce, self-deleting.
// UDP announces are refused when a SOCKS5 proxy is configured (no UDP associate).
class UdpTrackerClient : public QObject {
public:
    UdpTrackerClient(QObject* parent, int index, const QUrl& url,
                     const QByteArray& infoHash, const QByteArray& peerId,
                     qint64 downloaded, qint64 left, qint64 uploaded, quint16 listenPort,
                     bool allowLan,
                     std::function<void(int, const QByteArray&)> onPeers,
                     std::function<void(int)> onFail)
        : QObject(parent), index_(index), url_(url), socket_(new QUdpSocket(this)),
          timer_(new QTimer(this)), onPeers_(std::move(onPeers)), onFail_(std::move(onFail)),
          infoHash_(infoHash), peerId_(peerId), downloaded_(downloaded), left_(left),
          uploaded_(uploaded), port_(listenPort), allowLan_(allowLan) {
        timer_->setSingleShot(true);
        connect(timer_, &QTimer::timeout, this, [this]() { finish(false); });
        connect(socket_, &QUdpSocket::readyRead, this, [this]() { read(); });

        transactionId_ = QRandomGenerator::global()->generate();
        QByteArray request;
        append64(request, 0x41727101980ULL); // protocol id
        append32(request, 0);                // connect action
        append32(request, transactionId_);
        send(request);
    }

private:
    static void append16(QByteArray& out, quint16 value) {
        out.append(static_cast<char>((value >> 8) & 0xff));
        out.append(static_cast<char>(value & 0xff));
    }
    static void append32(QByteArray& out, quint32 value) {
        for (int shift = 24; shift >= 0; shift -= 8) {
            out.append(static_cast<char>((value >> shift) & 0xff));
        }
    }
    static void append64(QByteArray& out, quint64 value) {
        for (int shift = 56; shift >= 0; shift -= 8) {
            out.append(static_cast<char>((value >> shift) & 0xff));
        }
    }
    static quint32 read32(const QByteArray& in, int at) {
        quint32 value = 0;
        for (int i = 0; i < 4; ++i) {
            value = (value << 8) | static_cast<quint8>(in[at + i]);
        }
        return value;
    }
    static quint64 read64(const QByteArray& in, int at) {
        quint64 value = 0;
        for (int i = 0; i < 8; ++i) {
            value = (value << 8) | static_cast<quint8>(in[at + i]);
        }
        return value;
    }

    void send(const QByteArray& request) {
        const QString host = url_.host();
        const quint16 port = static_cast<quint16>(url_.port(6969));
        // Resolve the tracker hostname asynchronously, then send to the IP.
        QHostInfo::lookupHost(host, this, [this, request, port](const QHostInfo& info) {
            if (info.addresses().isEmpty()) {
                finish(false);
                return;
            }
            serverAddress_ = info.addresses().first();
            serverPort_ = port;
            if (!allowLan_ && !tortor::net::isPublicResolvedAddress(serverAddress_.toString())) {
                finish(false);
                return;
            }
            socket_->writeDatagram(request, serverAddress_, serverPort_);
            timer_->start(6000);
        });
    }

    void read() {
        while (socket_->hasPendingDatagrams()) {
            const QNetworkDatagram datagram = socket_->receiveDatagram();
            // BEP 15 responses must come from the tracker we contacted.
            if (normalizedHost(datagram.senderAddress()) != normalizedHost(serverAddress_) ||
                datagram.senderPort() != serverPort_) {
                continue;
            }
            const QByteArray data = datagram.data();
            if (data.size() < 8) continue;
            const quint32 action = read32(data, 0);
            if (read32(data, 4) != transactionId_) continue;

            if (stage_ == 0 && action == 0 && data.size() >= 16) {
                connectionId_ = read64(data, 8);
                stage_ = 1;
                QByteArray request;
                append64(request, connectionId_);
                append32(request, 1); // announce action
                append32(request, transactionId_);
                request.append(infoHash_);
                request.append(peerId_);
                append64(request, static_cast<quint64>(qMax<qint64>(0, downloaded_)));
                append64(request, static_cast<quint64>(qMax<qint64>(0, left_)));
                append64(request, static_cast<quint64>(qMax<qint64>(0, uploaded_)));
                append32(request, 0); // event: none
                append32(request, 0); // ip: 0 (tracker uses sender)
                append32(request, 0); // key
                append32(request, static_cast<quint32>(-1)); // num_want
                append16(request, port_);
                socket_->writeDatagram(request, datagram.senderAddress(), datagram.senderPort());
                timer_->start(6000);
            } else if (stage_ == 1 && action == 1 && data.size() >= 20) {
                peers_ = data.mid(20);
                finish(true);
                return;
            } else if (action == 3) { // error
                finish(false);
                return;
            }
        }
    }

    void finish(bool succeeded) {
        timer_->stop();
        if (succeeded) onPeers_(index_, peers_);
        else onFail_(index_);
        deleteLater();
    }

    int index_{0};
    QUrl url_;
    QUdpSocket* socket_{nullptr};
    QTimer* timer_{nullptr};
    std::function<void(int, const QByteArray&)> onPeers_;
    std::function<void(int)> onFail_;
    QByteArray infoHash_;
    QByteArray peerId_;
    qint64 downloaded_{0};
    qint64 left_{0};
    qint64 uploaded_{0};
    quint16 port_{6881};
    bool allowLan_{false};
    QHostAddress serverAddress_;
    quint16 serverPort_{0};
    quint32 transactionId_{0};
    quint64 connectionId_{0};
    int stage_{0};
    QByteArray peers_;
};

struct PeerConn {
    quint64 id{0};
    QTcpSocket* socket{nullptr};
    int torrentIndex{-1};
    QString host;
    QByteArray in;
    bool handshakeDone{false};
    bool interested{false};
    bool unchoked{false};
    bool uploadUnchoked{false};
    int piece{0};
    int nextOffset{0};
    int requested{0};
    QMap<int, QByteArray> pendingBlocks;
    QString address;
    int badPieces{0};
};

struct TorrentRuntime {
    TorrentInfo info;
    QString rootPath; // user-chosen download folder, never includes the torrent subfolder
    tortor::metainfo::TorrentMeta meta;
    QByteArray raw;
    QVector<int> filePriorities;
    QVector<bool> have;
    QVector<int> peers;
    QVector<QString> trackers;
    qint64 uploaded{0};
    qint64 previousDownloaded{0};
    qint64 previousUploaded{0};
    QVector<qint64> downSamples;
    QVector<qint64> upSamples;
    QHash<int, QSet<int>> receivedBlocks;
    int announceIn{1};
    int trackerCursor{0};
    bool demo{false};
};

struct EnginePrivate {
    QVector<TorrentRuntime> torrents;
    // Keyed by a stable id: removing one peer never invalidates another's id.
    QHash<quint64, PeerConn> peers;
    quint64 nextPeerId{1};
    int maxPeersPerIp{4};
    bool allowLan{false};
    bool egressReady{true};
    QTcpSocket* proxyProbe{nullptr};
    QNetworkAccessManager* manager{nullptr};
    NetInfo net;
    QString incompleteDir;
    QString moveCompletedDir;
    bool createTorrentFolder{true};
    QStringList watchFolders;
    QMap<QString, QDateTime> watchSeen;
    QByteArray peerId;
    int globalDownKib{0};
    int globalUpKib{0};
    int speedMode{0};
    double ratioTarget{1.5};
    bool proxyEnabled{false};
    QString proxyHost;
    int proxyPort{1080};
    QString proxyUser;
    QString proxyPassword;
    int tickCount{0};
};

Engine::Engine(QObject* parent)
    : QObject(parent), d(std::make_unique<EnginePrivate>()) {
    qRegisterMetaType<TorrentInfo>("TorrentInfo");
    qRegisterMetaType<QVector<TorrentInfo>>("QVector<TorrentInfo>");
    qRegisterMetaType<TorrentFileInfo>("TorrentFileInfo");
    qRegisterMetaType<QVector<TorrentFileInfo>>("QVector<TorrentFileInfo>");
    qRegisterMetaType<NetInfo>("NetInfo");

    d->peerId = tortor::net::randomPeerId();
    d->manager = new QNetworkAccessManager(this);
    connect(d->manager, &QNetworkAccessManager::finished,
            this, &Engine::onTrackerFinished);

    // Dedicated direct TCP probe to the SOCKS5 proxy (never proxied itself).
    d->proxyProbe = new QTcpSocket(this);
    connect(d->proxyProbe, &QTcpSocket::connected, this, &Engine::onProxyVerified);
    connect(d->proxyProbe, &QAbstractSocket::errorOccurred, this, &Engine::onProxyFailed);

    // Parent the timer so moveToThread() carries it into the engine thread.
    timer_.setParent(this);
    timer_.setInterval(1000);
    connect(&timer_, &QTimer::timeout, this, &Engine::tick);
}

void Engine::verifyEgress() {
    if (!d->proxyEnabled) {
        d->egressReady = true;
        d->net.killSwitchTripped = false;
        d->net.statusText = QStringLiteral("Direct mode - no proxy");
        return;
    }
    d->egressReady = false;
    d->net.statusText = QStringLiteral("SOCKS5 proxy unverified");
    if (d->proxyProbe->state() != QAbstractSocket::UnconnectedState) {
        d->proxyProbe->abort();
    }
    d->proxyProbe->setProxy(QNetworkProxy()); // probe the proxy directly
    d->proxyProbe->connectToHost(d->proxyHost, static_cast<quint16>(d->proxyPort));
}

void Engine::onProxyVerified() {
    d->egressReady = true;
    d->net.killSwitchTripped = false;
    d->net.statusText = QStringLiteral("SOCKS5 proxy verified");
    d->net.proxyConnected = true;
    publish();
}

void Engine::onProxyFailed() {
    d->egressReady = false;
    d->net.proxyConnected = false;
    if (d->net.killSwitchArmed) {
        d->net.killSwitchTripped = true;
        d->net.statusText = QStringLiteral("Kill switch tripped - proxy unreachable");
        for (auto& torrent : d->torrents) torrent.info.paused = true;
        for (auto& peer : d->peers) {
            if (peer.socket) {
                peer.socket->abort();
                peer.socket->deleteLater();
                peer.socket = nullptr;
            }
        }
        d->peers.clear();
        emit message(d->net.statusText);
    } else {
        d->net.statusText = QStringLiteral("SOCKS5 proxy unreachable (kill switch disarmed)");
    }
    publish();
}

QString stateDir();

void Engine::initialize() {
    loadState();
    verifyEgress();

    // Restore the queue in its saved order (# column rank).
    QSettings settings(stateDir() + QStringLiteral("/state.ini"), QSettings::IniFormat);
    const auto rows = settings.value(QStringLiteral("torrents")).toList();
    for (const auto& value : rows) {
        const QVariantMap map = value.toMap();
        const QByteArray raw = QByteArray::fromBase64(map.value(QStringLiteral("raw")).toByteArray());
        if (raw.isEmpty()) continue;
        QString root = map.value(QStringLiteral("root")).toString();
        if (root.isEmpty()) {
            // Repair entries saved before rootPath was persisted.
            root = stripTorrentSubfolder(map.value(QStringLiteral("savePath")).toString(),
                                         map.value(QStringLiteral("name")).toString());
        }
        addTorrentData(raw, root,
                       map.value(QStringLiteral("category")).toString(),
                       map.value(QStringLiteral("paused")).toBool(),
                       map.value(QStringLiteral("seedingStopped")).toBool());
    }

    timer_.start();
    publish();
}

Engine::~Engine() {
    saveState();
    for (auto& peer : d->peers) {
        if (peer.socket) peer.socket->deleteLater();
    }
}

void Engine::shutdown() {
    timer_.stop();
    saveState();
}

QString stateDir() {
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
}

void Engine::loadState() {
    const QString path = stateDir() + QStringLiteral("/state.ini");
    QSettings settings(path, QSettings::IniFormat);
    d->proxyEnabled = settings.value(QStringLiteral("proxy/enabled"), false).toBool();
    d->proxyHost = settings.value(QStringLiteral("proxy/host"), QStringLiteral("127.0.0.1")).toString();
    d->proxyPort = settings.value(QStringLiteral("proxy/port"), 1080).toInt();
    d->proxyUser = settings.value(QStringLiteral("proxy/user")).toString();
    d->proxyPassword = QString::fromUtf8(tortor::crypto::unprotectSecret(
        settings.value(QStringLiteral("proxy/password")).toString()));
    d->net.killSwitchArmed = settings.value(QStringLiteral("net/killSwitch"), true).toBool();
    d->allowLan = settings.value(QStringLiteral("net/allowLan"), false).toBool();
    d->net.encryption = settings.value(QStringLiteral("net/encryption"), true).toBool();
    d->speedMode = settings.value(QStringLiteral("speed/mode"), 0).toInt();
    d->ratioTarget = settings.value(QStringLiteral("seeding/ratio"), 1.5).toDouble();
    d->globalDownKib = settings.value(QStringLiteral("speed/down"), 0).toInt();
    d->globalUpKib = settings.value(QStringLiteral("speed/up"), 0).toInt();
    d->incompleteDir = settings.value(QStringLiteral("folders/incomplete")).toString();
    d->moveCompletedDir = settings.value(QStringLiteral("folders/moveCompleted")).toString();
    d->createTorrentFolder = settings.value(QStringLiteral("folders/createTorrentFolder"), true).toBool();
    d->watchFolders = settings.value(QStringLiteral("folders/watch")).toStringList();

    d->net.proxyEnabled = d->proxyEnabled;
    d->net.proxyHost = d->proxyHost;
    d->net.statusText = d->proxyEnabled
        ? QStringLiteral("SOCKS5 proxy configured - awaiting connection")
        : QStringLiteral("Direct mode - no proxy");
    d->net.speedMode = d->speedMode == 0 ? QStringLiteral("Maximum privacy")
        : (d->speedMode == 1 ? QStringLiteral("Balanced") : QStringLiteral("Maximum speed"));
    d->net.dhtEnabled = d->speedMode != 0;
    d->net.pexEnabled = d->speedMode != 0;
}

void Engine::saveState() {
    const QString dir = stateDir();
    QDir().mkpath(dir);
    QSettings settings(dir + QStringLiteral("/state.ini"), QSettings::IniFormat);
    settings.setValue(QStringLiteral("proxy/enabled"), d->proxyEnabled);
    settings.setValue(QStringLiteral("proxy/host"), d->proxyHost);
    settings.setValue(QStringLiteral("proxy/port"), d->proxyPort);
    settings.setValue(QStringLiteral("proxy/user"), d->proxyUser);
    settings.setValue(QStringLiteral("proxy/password"),
                      tortor::crypto::protectSecret(d->proxyPassword.toUtf8()));
    settings.setValue(QStringLiteral("net/killSwitch"), d->net.killSwitchArmed);
    settings.setValue(QStringLiteral("net/allowLan"), d->allowLan);
    settings.setValue(QStringLiteral("net/encryption"), d->net.encryption);
    settings.setValue(QStringLiteral("speed/mode"), d->speedMode);
    settings.setValue(QStringLiteral("seeding/ratio"), d->ratioTarget);
    settings.setValue(QStringLiteral("speed/down"), d->globalDownKib);
    settings.setValue(QStringLiteral("speed/up"), d->globalUpKib);
    settings.setValue(QStringLiteral("folders/incomplete"), d->incompleteDir);
    settings.setValue(QStringLiteral("folders/createTorrentFolder"), d->createTorrentFolder);
    settings.setValue(QStringLiteral("folders/moveCompleted"), d->moveCompletedDir);
    settings.setValue(QStringLiteral("folders/watch"), d->watchFolders);

    QVector<QVariant> rows;
    for (const auto& torrent : d->torrents) {
        if (torrent.demo) continue;
        QVariantMap row;
        row.insert(QStringLiteral("id"), torrent.info.id);
        row.insert(QStringLiteral("name"), torrent.info.name);
        row.insert(QStringLiteral("raw"), QString::fromLatin1(torrent.raw.toBase64()));
        row.insert(QStringLiteral("savePath"), torrent.info.savePath);
        row.insert(QStringLiteral("root"), torrent.rootPath.isEmpty()
                                              ? torrent.info.savePath : torrent.rootPath);
        row.insert(QStringLiteral("category"), torrent.info.category);
        row.insert(QStringLiteral("paused"), torrent.info.paused);
        row.insert(QStringLiteral("seedingStopped"), torrent.info.seedingStopped);
        row.insert(QStringLiteral("uploaded"), QString::number(torrent.uploaded));
        rows.append(row);
    }
    settings.setValue(QStringLiteral("torrents"), rows);
}

void Engine::publish() {
    QVector<TorrentInfo> rows;
    rows.reserve(d->torrents.size());
    for (auto& torrent : d->torrents) {
        TorrentInfo info = torrent.info;
        const qint64 delta = std::max<qint64>(0, info.downloaded - torrent.previousDownloaded);
        const qint64 upDelta = std::max<qint64>(0, torrent.uploaded - torrent.previousUploaded);
        torrent.downSamples.push_back(delta);
        torrent.upSamples.push_back(upDelta);
        if (torrent.downSamples.size() > 6) torrent.downSamples.removeFirst();
        if (torrent.upSamples.size() > 6) torrent.upSamples.removeFirst();
        qint64 downSum = 0;
        qint64 upSum = 0;
        for (const qint64 sample : torrent.downSamples) downSum += sample;
        for (const qint64 sample : torrent.upSamples) upSum += sample;
        info.downSpeed = static_cast<double>(downSum) /
                         static_cast<double>(torrent.downSamples.size());
        info.upSpeed = static_cast<double>(upSum) /
                       static_cast<double>(torrent.upSamples.size());
        if (info.size > 0) {
            info.progress = std::min<double>(1.0,
                static_cast<double>(info.downloaded) / static_cast<double>(info.size));
        }
        if (info.downloaded > 0) info.ratio = static_cast<double>(torrent.uploaded) / info.downloaded;
        if (info.downSpeed > 1 && info.downloaded < info.size) {
            info.eta = static_cast<int>((info.size - info.downloaded) / info.downSpeed);
        } else {
            info.eta = -1;
        }
        rows.push_back(info);
    }
    // Snapshots are copied by value; no engine state crosses the thread boundary.
    for (auto& torrent : d->torrents) {
        torrent.previousDownloaded = torrent.info.downloaded;
        torrent.previousUploaded = torrent.uploaded;
    }
    emit snapshot(rows, d->net);
}

void Engine::addTorrentData(const QByteArray& data, const QString& savePath,
                            const QString& category, bool startPaused, bool stopped) {
    Limits limits;
    auto parsed = tortor::metainfo::parse(toSpan(data), limits);
    if (!parsed.ok()) {
        emit message(QStringLiteral("Failed to parse torrent: invalid or unsupported file"));
        return;
    }

    for (const auto& existing : d->torrents) {
        if (existing.meta.infoHashV1.has_value() &&
            QString::fromStdString(*existing.meta.infoHashV1) ==
            QString::fromStdString(*parsed.value().infoHashV1)) {
            emit message(QStringLiteral("Torrent is already in the list"));
            return;
        }
    }

    TorrentRuntime runtime;
    runtime.raw = data;
    runtime.meta = std::move(parsed.value());
    runtime.info.id = hexOf(QByteArray::fromStdString(*runtime.meta.infoHashV1)).left(16);
    runtime.info.name = QString::fromStdString(runtime.meta.name);
    runtime.info.infoHash = hexOf(QByteArray::fromStdString(*runtime.meta.infoHashV1));
    runtime.info.size = static_cast<qint64>(runtime.meta.totalLength());
    runtime.rootPath = savePath;

    // uTorrent-style: each torrent gets its own subfolder named after the torrent.
    QString effectivePath = savePath;
    if (d->createTorrentFolder) {
        const auto safeName = tortor::metainfo::sanitizeName(runtime.meta.name, limits);
        if (safeName.ok()) {
            effectivePath = QDir(savePath).filePath(QString::fromStdString(safeName.value()));
            QDir().mkpath(effectivePath);
        }
    }
    runtime.info.savePath = effectivePath;
    runtime.info.category = category;
    runtime.info.paused = startPaused || stopped;
    runtime.info.seedingStopped = stopped;
    runtime.info.status = stopped ? QStringLiteral("Stopped")
                                  : (startPaused ? QStringLiteral("Paused")
                                                 : QStringLiteral("Downloading"));
    runtime.filePriorities.fill(1, runtime.meta.files.size());
    runtime.have.fill(false, runtime.meta.pieceHashes.size());
    for (const auto& tracker : runtime.meta.trackers) {
        runtime.trackers.push_back(QString::fromStdString(tracker));
    }
    // Try UDP trackers first: they return peers fastest and HTTP ones often hang.
    std::stable_sort(runtime.trackers.begin(), runtime.trackers.end(),
                     [](const QString& lhs, const QString& rhs) {
        return lhs.startsWith(QStringLiteral("udp:"), Qt::CaseInsensitive) &&
               !rhs.startsWith(QStringLiteral("udp:"), Qt::CaseInsensitive);
    });

    const QDir target(effectivePath);
    if (!target.exists() || !QFileInfo(effectivePath).isWritable()) {
        runtime.info.status = QStringLiteral("Folder missing");
        runtime.info.error = QStringLiteral("Save folder is missing or not writable");
        runtime.info.paused = true;
        emit message(runtime.info.error);
    } else if (runtime.info.size > 0) {
        for (const auto& file : runtime.meta.files) {
            const auto safe = tortor::metainfo::sanitizePath(file.path, limits);
            if (!safe.ok()) continue;
            QString filePath = effectivePath;
            for (const auto& component : safe.value().components) {
                filePath = QDir(filePath).filePath(QString::fromStdString(component));
            }
            QDir().mkpath(QFileInfo(filePath).absolutePath());
            QString fileError;
            if (!tortor::storage::preallocateConfined(savePath, filePath,
                                                      static_cast<qint64>(file.length),
                                                      &fileError)) {
                emit message(QStringLiteral("Unsafe file path rejected: %1").arg(fileError));
            }
        }
    }

    d->torrents.push_back(std::move(runtime));
    emit message(QStringLiteral("Added %1").arg(d->torrents.last().info.name));
    saveState();
    publish();
}

void Engine::addDemoTorrent(const QString& name, const QString& savePath) {
    TorrentRuntime runtime;
    runtime.demo = true;
    runtime.info.id = QStringLiteral("demo-%1").arg(d->torrents.size() + 1);
    runtime.info.name = name.isEmpty() ? QStringLiteral("ubuntu-24.04-desktop-amd64.iso") : name;
    runtime.info.infoHash = QStringLiteral("0000000000000000000000000000000000000000");
    runtime.info.savePath = savePath;
    runtime.info.category = QStringLiteral("Linux");
    runtime.info.size = 2'800'000'000LL;
    runtime.info.status = QStringLiteral("Downloading");
    runtime.info.paused = false;
    d->torrents.push_back(std::move(runtime));
    emit message(QStringLiteral("Demo torrent added - no network traffic is generated"));
    publish();
}

void Engine::addMagnet(const QString& magnet, const QString& savePath,
                       const QString& category, bool startPaused) {
    QUrl url(magnet);
    const QString xt = QUrlQuery(url.query()).queryItemValue(QStringLiteral("xt"));
    const QString hash = xt.section(QLatin1Char(':'), -1);
    if (hash.size() != 40 || !hash.contains(QRegularExpression(QStringLiteral("^[0-9a-fA-F]+$")))) {
        emit message(QStringLiteral("Invalid magnet link: missing or malformed info-hash"));
        return;
    }
    TorrentRuntime runtime;
    runtime.info.id = hash.left(16).toLower();
    runtime.info.infoHash = hash.toLower();
    runtime.info.name = QUrlQuery(url.query()).queryItemValue(QStringLiteral("dn"));
    if (runtime.info.name.isEmpty()) runtime.info.name = QStringLiteral("Magnet (metadata pending)");
    runtime.info.savePath = savePath;
    runtime.info.category = category;
    runtime.info.paused = startPaused;
    runtime.info.status = QStringLiteral("Fetching metadata");
    runtime.info.error = QStringLiteral("Metadata exchange (BEP 9) is not enabled in this build");
    d->torrents.push_back(std::move(runtime));
    emit message(runtime.info.error);
    publish();
}

void Engine::removeTorrent(const QString& id, bool removeData) {
    for (int i = 0; i < d->torrents.size(); ++i) {
        if (d->torrents[i].info.id != id) continue;
        if (removeData && !d->torrents[i].demo) {
            const Limits limits;
            for (const auto& file : d->torrents[i].meta.files) {
                const auto safe = tortor::metainfo::sanitizePath(file.path, limits);
                if (!safe.ok()) continue;
                QString path = d->torrents[i].info.savePath;
                for (const auto& component : safe.value().components) {
                    path = QDir(path).filePath(QString::fromStdString(component));
                }
                QString deleteError;
                (void)tortor::storage::removeConfined(d->torrents[i].info.savePath, path,
                                                      &deleteError);
            }
        }
        d->torrents.removeAt(i);
        break;
    }
    // Torrent indices are positional, so drop all peer connections on removal.
    for (auto& peer : d->peers) {
        if (peer.socket) {
            peer.socket->abort();
            peer.socket->deleteLater();
            peer.socket = nullptr;
        }
    }
    d->peers.clear();
    saveState();
    publish();
}

void Engine::setPaused(const QString& id, bool paused) {
    for (auto& torrent : d->torrents) {
        if (torrent.info.id != id) continue;
        torrent.info.paused = paused;
        if (!paused) {
            torrent.info.seedingStopped = false;
            torrent.info.status = torrent.info.downloaded >= torrent.info.size
                                      ? QStringLiteral("Seeding") : QStringLiteral("Downloading");
        } else if (torrent.info.seedingStopped) {
            torrent.info.status = QStringLiteral("Stopped");
        } else {
            torrent.info.status = QStringLiteral("Paused");
        }
        if (paused) {
            // Drop peer slots entirely; stale entries would block reconnects.
            for (auto& peer : d->peers) {
                if (peer.socket) {
                    peer.socket->abort();
                    peer.socket->deleteLater();
                    peer.socket = nullptr;
                }
            }
            d->peers.clear();
        } else {
            torrent.announceIn = 1; // re-announce immediately on resume
        }
    }
    publish();
}

void Engine::forceStart(const QString& id) {
    for (auto& torrent : d->torrents) {
        if (torrent.info.id != id) continue;
        torrent.info.paused = false;
        torrent.info.seedingStopped = false;
        torrent.info.forceStarted = true;
        torrent.info.status = QStringLiteral("Force started");
    }
    publish();
}

void Engine::stopSeeding(const QString& id) {
    for (auto& torrent : d->torrents) {
        if (torrent.info.id != id) continue;
        torrent.info.paused = true;
        torrent.info.seedingStopped = true;
        torrent.info.status = QStringLiteral("Stopped");
        torrent.info.downSpeed = 0;
        torrent.info.upSpeed = 0;
        emit message(QStringLiteral("Stopped seeding %1").arg(torrent.info.name));
    }
    for (auto& peer : d->peers) {
        if (peer.socket) {
            peer.socket->abort();
            peer.socket->deleteLater();
            peer.socket = nullptr;
        }
    }
    d->peers.clear();
    publish();
}

void Engine::setRatioTarget(double ratio) {
    d->ratioTarget = ratio;
    saveState();
}

void Engine::recheck(const QString& id) {
    for (auto& torrent : d->torrents) {
        if (torrent.info.id != id) continue;
        torrent.have.fill(false, torrent.meta.pieceHashes.size());
        torrent.receivedBlocks.clear();
        torrent.downSamples.clear();
        torrent.info.downloaded = 0;
        torrent.info.seedingStopped = false;
        torrent.info.status = QStringLiteral("Rechecking");
        emit message(QStringLiteral("Recheck started for %1").arg(torrent.info.name));
    }
    publish();
}

void Engine::setPriority(const QString& id, int priority) {
    for (auto& torrent : d->torrents) {
        if (torrent.info.id != id) continue;
        torrent.info.priority = priority;
    }
    publish();
}

void Engine::setLocation(const QString& id, const QString& path, bool moveFiles) {
    for (auto& torrent : d->torrents) {
        if (torrent.info.id != id) continue;
        const QString oldPath = torrent.info.savePath;
        if (moveFiles && !torrent.demo) {
            const Limits limits;
            for (const auto& file : torrent.meta.files) {
                const auto safe = tortor::metainfo::sanitizePath(file.path, limits);
                if (!safe.ok()) continue;
                QString rel;
                for (const auto& component : safe.value().components) {
                    if (!rel.isEmpty()) rel += QLatin1Char('/');
                    rel += QString::fromStdString(component);
                }
                QFile::rename(QDir(oldPath).filePath(rel), QDir(path).filePath(rel));
            }
        }
        torrent.rootPath = path;
        QString effective = path;
        if (d->createTorrentFolder) {
            const auto safeName = tortor::metainfo::sanitizeName(torrent.meta.name, Limits{});
            if (safeName.ok()) {
                effective = QDir(path).filePath(QString::fromStdString(safeName.value()));
                QDir().mkpath(effective);
            }
        }
        torrent.info.savePath = effective;
        emit message(QStringLiteral("Location changed for %1").arg(torrent.info.name));
    }
    saveState();
    publish();
}

void Engine::reorderTorrents(const QStringList& ids) {
    QVector<TorrentRuntime> reordered;
    reordered.reserve(d->torrents.size());
    for (const auto& id : ids) {
        for (auto& torrent : d->torrents) {
            if (torrent.info.id == id) {
                reordered.push_back(std::move(torrent));
                break;
            }
        }
    }
    for (auto& torrent : d->torrents) {
        if (!ids.contains(torrent.info.id)) reordered.push_back(std::move(torrent));
    }
    d->torrents = std::move(reordered);

    // Peer slots are positional; drop connections after a rank change.
    for (auto& peer : d->peers) {
        if (peer.socket) {
            peer.socket->abort();
            peer.socket->deleteLater();
            peer.socket = nullptr;
        }
    }
    d->peers.clear();
    saveState();
    publish();
}

void Engine::setProxy(bool enabled, const QString& host, int port,
                      const QString& user, const QString& password) {
    d->proxyEnabled = enabled;
    d->proxyHost = host;
    d->proxyPort = port;
    d->proxyUser = user;
    d->proxyPassword = password;
    d->net.proxyEnabled = enabled;
    d->net.proxyHost = host;
    if (enabled) {
        for (auto& peer : d->peers) {
            if (peer.socket) peer.socket->abort();
        }
        verifyEgress();
    } else {
        verifyEgress();
    }
    emit message(d->net.statusText);
    saveState();
    publish();
}

void Engine::setKillSwitch(bool armed) {
    d->net.killSwitchArmed = armed;
    d->net.killSwitchTripped = false;
    emit message(armed ? QStringLiteral("Kill switch armed")
                       : QStringLiteral("Kill switch DISARMED - privacy risk"));
    saveState();
    publish();
}

void Engine::setAllowLan(bool enabled) {
    d->allowLan = enabled;
    emit message(enabled ? QStringLiteral("LAN peers allowed (only use on a trusted network)")
                         : QStringLiteral("LAN peers blocked"));
    saveState();
    publish();
}

void Engine::setLimits(int globalDownKib, int globalUpKib) {
    d->globalDownKib = globalDownKib;
    d->globalUpKib = globalUpKib;
    saveState();
}

void Engine::setSpeedMode(int mode) {
    d->speedMode = mode;
    d->net.dhtEnabled = mode != 0;
    d->net.pexEnabled = mode != 0;
    d->net.speedMode = mode == 0 ? QStringLiteral("Maximum privacy")
        : (mode == 1 ? QStringLiteral("Balanced") : QStringLiteral("Maximum speed"));
    emit message(QStringLiteral("Speed mode: %1").arg(d->net.speedMode));
    saveState();
    publish();
}

void Engine::setFolders(const QString& incomplete, const QString& moveCompleted) {
    d->incompleteDir = incomplete;
    d->moveCompletedDir = moveCompleted;
    saveState();
}

void Engine::setCreateTorrentFolder(bool enabled) {
    d->createTorrentFolder = enabled;
    emit message(enabled ? QStringLiteral("New torrents will use a folder named after the torrent")
                         : QStringLiteral("New torrents will write directly into the save folder"));
    saveState();
}

void Engine::addWatchFolder(const QString& path) {
    if (!path.isEmpty() && !d->watchFolders.contains(path)) {
        d->watchFolders.append(path);
        saveState();
    }
}

void Engine::removeWatchFolder(const QString& path) {
    d->watchFolders.removeAll(path);
    saveState();
}

void Engine::requestDetail(const QString& id) {
    for (const auto& torrent : d->torrents) {
        if (torrent.info.id != id) continue;
        QVector<TorrentFileInfo> files;
        for (std::size_t i = 0; i < torrent.meta.files.size(); ++i) {
            TorrentFileInfo file;
            QString path;
            for (const auto& part : torrent.meta.files[i].path) {
                if (!path.isEmpty()) path += QLatin1Char('/');
                path += QString::fromStdString(part);
            }
            file.path = path;
            file.size = static_cast<qint64>(torrent.meta.files[i].length);
            file.priority = i < static_cast<std::size_t>(torrent.filePriorities.size())
                                ? torrent.filePriorities[static_cast<qsizetype>(i)] : 1;
            files.push_back(file);
        }
        QStringList peerList;
        for (const auto& peer : d->peers) {
            if (peer.socket && peer.torrentIndex >= 0 && peer.torrentIndex < d->torrents.size() &&
                d->torrents[peer.torrentIndex].info.id == id) {
                peerList.push_back(peer.address);
            }
        }
        emit detail(id, files, torrent.trackers, peerList);
        return;
    }
}

void Engine::checkLeak() {
    QString result;
    if (d->proxyEnabled) {
        result = QStringLiteral(
            "Leak self-check (static): all socket creation in this build is routed through "
            "QtNetwork's SOCKS5 proxy engine. DNS is sent to the proxy. UDP trackers, DHT, "
            "PEX, LSD, UPnP and incoming connections are disabled in Maximum privacy mode. "
            "For a definitive check, run a packet capture while a torrent is active.");
    } else {
        result = QStringLiteral(
            "Leak self-check: no proxy is configured. Traffic uses the system routing table "
            "and the proxy/VPN kill switch cannot protect you. Enable SOCKS5 or bind a VPN "
            "interface before downloading.");
    }
    emit leakResult(result);
}

void Engine::tick() {
    ++d->tickCount;
    if (d->proxyEnabled && d->tickCount % 30 == 0) verifyEgress();

    for (const auto& folder : d->watchFolders) {
        const QDir dir(folder);
        if (!dir.exists()) continue;
        const QStringList files = dir.entryList({QStringLiteral("*.torrent")}, QDir::Files);
        for (const auto& file : files) {
            const QString path = dir.filePath(file);
            if (d->watchSeen.contains(path)) continue;
            d->watchSeen.insert(path, QDateTime::currentDateTime());
            QFile f(path);
            if (f.open(QIODevice::ReadOnly)) {
                addTorrentData(f.readAll(), d->incompleteDir.isEmpty()
                    ? QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)
                    : d->incompleteDir, QStringLiteral("Watched"), false);
            }
        }
    }

    // Bound watch-folder bookkeeping (F-12).
    for (auto it = d->watchSeen.begin(); it != d->watchSeen.end();) {
        if (!QFileInfo::exists(it.key()) || it.value().addDays(1) < QDateTime::currentDateTime()) {
            it = d->watchSeen.erase(it);
        } else {
            ++it;
        }
    }

    for (int i = 0; i < d->torrents.size(); ++i) {
        auto& torrent = d->torrents[i];
        const QFileInfo folder(torrent.info.savePath);
        if (!folder.exists() || !folder.isWritable()) {
            torrent.info.status = QStringLiteral("Folder missing");
            torrent.info.error = QStringLiteral("Save folder is unavailable - torrent paused");
            for (auto& peer : d->peers) {
                if (peer.socket && peer.torrentIndex == i) peer.socket->abort();
            }
            continue;
        }
        if (torrent.info.error == QStringLiteral("Save folder is unavailable - torrent paused")) {
            torrent.info.error.clear();
            torrent.info.status = torrent.info.paused ? QStringLiteral("Paused") : QStringLiteral("Downloading");
        }

        if (torrent.demo && !torrent.info.paused) {
            const qint64 step = (d->globalDownKib > 0 ? d->globalDownKib : 1800) * 1024;
            torrent.info.downloaded = qMin(torrent.info.size, torrent.info.downloaded + step);
            if (torrent.info.downloaded >= torrent.info.size) {
                torrent.info.status = QStringLiteral("Seeding");
                torrent.uploaded += 40 * 1024;
            }
            continue;
        }

        if (torrent.info.size > 0 && torrent.info.downloaded >= torrent.info.size) {
            if (!torrent.info.paused) {
                torrent.info.status = QStringLiteral("Seeding");
            }
            torrent.downSamples.clear(); // seeding shows 0 down, not a decaying average
            torrent.info.downloaded = torrent.info.size; // discard in-flight overshoot
            continue;
        }
        if (torrent.info.paused) continue;
        if (torrent.info.error.isEmpty()) {
            torrent.info.status = QStringLiteral("Downloading");
        }
        if (--torrent.announceIn <= 0) {
            torrent.announceIn = 30;
            announce(i);
        }
    }

    // Token bucket: pause peer reads when the global limit would be exceeded.
    if (d->globalDownKib > 0) {
        const qint64 budget = d->globalDownKib * 1024;
        qint64 used = 0;
        for (const auto& torrent : d->torrents) used += torrent.info.downSpeed;
        if (used > budget) {
            for (auto& peer : d->peers) {
                if (peer.socket && peer.unchoked) peer.socket->setReadBufferSize(4096);
            }
        }
    }

    publish();
}

void Engine::announce(int index) {
    if (!d->egressReady) return;
    if (index < 0 || index >= d->torrents.size()) return;
    const auto& torrent = d->torrents[index];
    if (torrent.trackers.isEmpty()) return;
    const QString& tracker = torrent.trackers[torrent.trackerCursor % torrent.trackers.size()];
    QUrl url(tracker);
    if (!tortor::net::isAllowedTrackerUrl(url)) {
        ++d->torrents[index].trackerCursor;
        d->torrents[index].announceIn = 3;
        emit message(QStringLiteral("Tracker rejected by outbound policy"));
        return;
    }
    if (url.scheme().compare(QStringLiteral("udp"), Qt::CaseInsensitive) == 0) {
        if (d->proxyEnabled) {
            // SOCKS5 without UDP associate cannot carry UDP trackers.
            emit message(QStringLiteral("UDP tracker skipped (proxy does not support UDP associate)"));
            return;
        }
        auto* client = new UdpTrackerClient(
            this, index, url,
            QByteArray::fromStdString(*torrent.meta.infoHashV1), d->peerId,
            torrent.info.downloaded, torrent.info.size - torrent.info.downloaded,
            torrent.uploaded, 6881, d->allowLan,
            [this](int i, const QByteArray& compact) {
                if (i < 0 || i >= d->torrents.size()) return;
                addPeersFromCompact(i, compact);
                d->torrents[i].announceIn = 30;
                d->torrents[i].info.error.clear();
                publish();
            },
            [this](int i) {
                if (i < 0 || i >= d->torrents.size()) return;
                ++d->torrents[i].trackerCursor;
                d->torrents[i].announceIn = 3;
                d->torrents[i].info.error.clear();
                publish();
            });
        (void)client;
        return;
    }
    QUrlQuery query(url);
    // QUrlQuery percent-encodes values itself; pass raw 20-byte values as Latin1.
    query.addQueryItem(QStringLiteral("info_hash"),
                       QString::fromLatin1(QByteArray::fromStdString(*torrent.meta.infoHashV1)));
    query.addQueryItem(QStringLiteral("peer_id"), QString::fromLatin1(d->peerId));
    query.addQueryItem(QStringLiteral("uploaded"), QString::number(torrent.uploaded));
    query.addQueryItem(QStringLiteral("downloaded"), QString::number(torrent.info.downloaded));
    query.addQueryItem(QStringLiteral("left"), QString::number(torrent.info.size - torrent.info.downloaded));
    query.addQueryItem(QStringLiteral("port"), QString::number(6881));
    query.addQueryItem(QStringLiteral("compact"), QStringLiteral("1"));
    query.addQueryItem(QStringLiteral("event"), torrent.info.downloaded == 0
        ? QStringLiteral("started") : QStringLiteral(""));
    url.setQuery(query);

    if (d->proxyEnabled) {
        d->manager->setProxy(QNetworkProxy(QNetworkProxy::Socks5Proxy, d->proxyHost,
                                           static_cast<quint16>(d->proxyPort),
                                           d->proxyUser, d->proxyPassword));
    } else {
        d->manager->setProxy(QNetworkProxy());
    }
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::User, index);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::UserVerifiedRedirectPolicy);
    request.setTransferTimeout(5000);
    QNetworkReply* reply = d->manager->get(request);
    reply->setProperty("torrentIndex", index);
    connect(reply, &QNetworkReply::redirected, this, [this, reply](const QUrl& target) {
        if (tortor::net::isAllowedTrackerUrl(target)) {
            reply->redirectAllowed();
        } else {
            reply->abort(); // never follow a redirect into a protected address
        }
    });
}

void Engine::onTrackerFinished(QNetworkReply* reply) {
    if (reply->property("tortorHandled").toBool()) return;
    reply->setProperty("tortorHandled", true);
    bool converted{false};
    const int index = reply->property("torrentIndex").toInt(&converted);
    if (!converted) return;
    reply->deleteLater();
    if (index < 0 || index >= d->torrents.size()) return;
    if (reply->error() != QNetworkReply::NoError) {
        // A tracker timeout is routine: rotate to the next tracker and retry soon.
        auto& torrent = d->torrents[index];
        ++torrent.trackerCursor;
        torrent.announceIn = 10;
        torrent.info.error.clear();

        const bool proxyFailure =
            reply->error() == QNetworkReply::ProxyConnectionRefusedError ||
            reply->error() == QNetworkReply::ProxyNotFoundError ||
            reply->error() == QNetworkReply::ProxyTimeoutError ||
            reply->error() == QNetworkReply::ProxyAuthenticationRequiredError;
        if (d->proxyEnabled && d->net.killSwitchArmed && proxyFailure) {
            d->net.killSwitchTripped = true;
            d->net.statusText = QStringLiteral("Kill switch tripped - proxy unreachable");
            for (auto& active : d->torrents) active.info.paused = true;
            for (auto& peer : d->peers) {
                if (peer.socket) {
                    peer.socket->abort();
                    peer.socket->deleteLater();
                    peer.socket = nullptr;
                }
            }
            d->peers.clear();
            emit message(d->net.statusText);
        }
        publish();
        return;
    }
    d->torrents[index].info.error.clear();
    d->torrents[index].announceIn = 30;
    // Bound the response before it is accumulated (F-01).
    const qint64 maxResponse = static_cast<qint64>(Limits{}.maxBytes);
    QByteArray body;
    body.reserve(64 * 1024);
    while (reply->bytesAvailable() > 0 && body.size() < maxResponse) {
        const qint64 chunkSize = qMin<qint64>(64 * 1024, maxResponse - body.size());
        const QByteArray chunk = reply->read(chunkSize);
        if (chunk.isEmpty()) break;
        body.append(chunk);
    }
    if (reply->bytesAvailable() > 0 || body.size() >= maxResponse) {
        emit message(QStringLiteral("Tracker response exceeded the size limit"));
        reply->abort();
        ++d->torrents[index].trackerCursor;
        d->torrents[index].announceIn = 30;
        publish();
        return;
    }
    auto decoded = tortor::bencode::decode(toSpan(body), Limits{});
    if (!decoded.ok()) return;
    const auto* peersValue = decoded.value().find(QStringLiteral("peers").toStdString());
    if (!peersValue || peersValue->kind != tortor::bencode::Value::Kind::String) return;
    addPeersFromCompact(index, QByteArray::fromStdString(peersValue->str));
}

void Engine::addPeersFromCompact(int index, const QByteArray& compact) {
    if (index < 0 || index >= d->torrents.size()) return;
    for (int offset = 0; offset + 6 <= compact.size(); offset += 6) {
        const auto ip = QStringLiteral("%1.%2.%3.%4")
            .arg(static_cast<quint8>(compact[offset]))
            .arg(static_cast<quint8>(compact[offset + 1]))
            .arg(static_cast<quint8>(compact[offset + 2]))
            .arg(static_cast<quint8>(compact[offset + 3]));
        const quint16 port = static_cast<quint16>(
            (static_cast<quint8>(compact[offset + 4]) << 8) |
            static_cast<quint8>(compact[offset + 5]));
        startPeer(index, ip, port);
    }
}

void Engine::broadcastHave(int torrentIndex, int pieceIndex) {
    QByteArray message;
    const quint32 length = 5;
    for (int shift = 24; shift >= 0; shift -= 8) {
        message.append(static_cast<char>((length >> shift) & 0xff));
    }
    message.append(static_cast<char>(4)); // have
    const auto index = static_cast<quint32>(pieceIndex);
    for (int shift = 24; shift >= 0; shift -= 8) {
        message.append(static_cast<char>((index >> shift) & 0xff));
    }
    for (auto& peer : d->peers) {
        if (peer.socket && peer.torrentIndex == torrentIndex) {
            peer.socket->write(message);
        }
    }
}

void Engine::startPeer(int torrentIndex, const QString& host, quint16 port) {
    if (!d->egressReady) return;
    if (d->peers.size() >= 40) return;

    // Reject private/loopback endpoints unless LAN peers are explicitly allowed.
    if (!d->allowLan && !tortor::net::isPublicEndpoint(host)) return;

    const QString address = QStringLiteral("%1:%2").arg(host).arg(port);
    int sameIp = 0;
    for (const auto& existing : d->peers) {
        if (existing.address == address) return;
        if (existing.host == host) ++sameIp;
    }
    if (sameIp >= d->maxPeersPerIp) return;

    PeerConn peer;
    peer.id = d->nextPeerId++;
    peer.torrentIndex = torrentIndex;
    peer.host = host;
    peer.address = address;
    peer.socket = new QTcpSocket(this);
    if (d->proxyEnabled) {
        peer.socket->setProxy(QNetworkProxy(QNetworkProxy::Socks5Proxy, d->proxyHost,
            static_cast<quint16>(d->proxyPort), d->proxyUser, d->proxyPassword));
    }
    connect(peer.socket, &QTcpSocket::connected, this, &Engine::onPeerConnected);
    connect(peer.socket, &QTcpSocket::readyRead, this, &Engine::onPeerReadyRead);
    connect(peer.socket, &QTcpSocket::disconnected, this, &Engine::onPeerDisconnected);
    connect(peer.socket, &QAbstractSocket::errorOccurred, this, &Engine::onPeerError);
    d->peers.insert(peer.id, peer);
    d->peers[peer.id].socket->connectToHost(host, port);
}

quint64 peerIdFor(QObject* sender, const QHash<quint64, PeerConn>& peers) {
    auto* socket = qobject_cast<QTcpSocket*>(sender);
    for (auto it = peers.constBegin(); it != peers.constEnd(); ++it) {
        if (it.value().socket == socket) return it.key();
    }
    return 0;
}

void Engine::onPeerConnected() {
    const quint64 pid = peerIdFor(sender(), d->peers);
    auto it = d->peers.find(pid);
    if (pid == 0 || it == d->peers.end()) return;
    auto& peer = it.value();
    if (peer.torrentIndex < 0 || peer.torrentIndex >= d->torrents.size()) {
        peer.socket->abort();
        return;
    }
    const auto& torrent = d->torrents[peer.torrentIndex];
    QByteArray handshake;
    handshake.append(static_cast<char>(19));
    handshake.append(QStringLiteral("BitTorrent protocol").toLatin1());
    handshake.append(QByteArray(8, '\0'));
    handshake.append(QByteArray::fromStdString(*torrent.meta.infoHashV1));
    handshake.append(d->peerId);
    peer.socket->write(handshake);

    // Advertise our pieces so peers can request uploads from us.
    const bool complete = torrent.info.size > 0 &&
                          torrent.info.downloaded >= torrent.info.size;
    const int pieceCount = static_cast<int>(torrent.meta.pieceHashes.size());
    QByteArray bitfield(static_cast<int>((pieceCount + 7) / 8), '\0');
    for (int i = 0; i < pieceCount; ++i) {
        if (complete || (i < torrent.have.size() && torrent.have[i])) {
            bitfield[static_cast<int>(i / 8)] =
                static_cast<char>(static_cast<quint8>(bitfield[static_cast<int>(i / 8)]) |
                                  (0x80 >> (i % 8)));
        }
    }
    QByteArray message;
    const quint32 length = static_cast<quint32>(1 + bitfield.size());
    for (int shift = 24; shift >= 0; shift -= 8) {
        message.append(static_cast<char>((length >> shift) & 0xff));
    }
    message.append(static_cast<char>(5)); // bitfield
    message.append(bitfield);
    peer.socket->write(message);
    peer.socket->flush();
}

void Engine::onPeerReadyRead() {
    const quint64 pid = peerIdFor(sender(), d->peers);
    auto it = d->peers.find(pid);
    if (pid == 0 || it == d->peers.end()) return;
    auto& peer = it.value();
    peer.in.append(peer.socket->readAll());
    processPeerData(pid);
}

void Engine::onPeerDisconnected() {
    const quint64 pid = peerIdFor(sender(), d->peers);
    auto it = d->peers.find(pid);
    if (pid == 0 || it == d->peers.end()) return;
    if (it.value().socket) it.value().socket->deleteLater();
    d->peers.remove(pid); // free the slot for future reconnects
}

void Engine::onPeerError() {
    const quint64 pid = peerIdFor(sender(), d->peers);
    auto it = d->peers.find(pid);
    if (pid == 0 || it == d->peers.end()) return;
    if (it.value().socket) it.value().socket->abort();
}

void Engine::processPeerData(quint64 peerId) {
    auto it = d->peers.find(peerId);
    if (it == d->peers.end()) return;
    auto& peer = it.value();
    if (!peer.socket) return;
    if (peer.torrentIndex < 0 || peer.torrentIndex >= d->torrents.size()) {
        peer.socket->abort();
        return;
    }
    if (!peer.handshakeDone) {
        if (peer.in.size() < 68) return;
        const auto& handshakeTorrent = d->torrents[peer.torrentIndex];
        const QByteArray expectedHash =
            QByteArray::fromStdString(*handshakeTorrent.meta.infoHashV1);
        if (static_cast<quint8>(peer.in[0]) != 19 ||
            peer.in.mid(1, 19) != QByteArrayLiteral("BitTorrent protocol") ||
            peer.in.mid(28, 20) != expectedHash) {
            peer.socket->abort();
            return;
        }
        peer.in.remove(0, 68);
        peer.handshakeDone = true;
        QByteArray interested;
        interested.append(static_cast<char>(0));
        interested.append(static_cast<char>(0));
        interested.append(static_cast<char>(0));
        interested.append(static_cast<char>(1));
        interested.append(static_cast<char>(2));
        peer.socket->write(interested);
    }

    while (peer.in.size() >= 4) {
        const quint32 length = (static_cast<quint8>(peer.in[0]) << 24) |
                               (static_cast<quint8>(peer.in[1]) << 16) |
                               (static_cast<quint8>(peer.in[2]) << 8) |
                               static_cast<quint8>(peer.in[3]);
        if (length > 2u * 1024u * 1024u) {
            peer.socket->abort();
            return;
        }
        if (static_cast<qint64>(peer.in.size()) < 4 + static_cast<qint64>(length)) return;

        const char id = length > 0 ? peer.in[4] : static_cast<char>(-1);
        const QByteArray payload = peer.in.mid(5, static_cast<int>(length) - 1);
        peer.in.remove(0, static_cast<int>(4 + length));

        if (length == 0) continue; // keep-alive

        if (id == 2 && !peer.interested) { // Interested -> unchoke if we can serve
            peer.interested = true;
            auto& uploadTorrent = d->torrents[peer.torrentIndex];
            if (uploadTorrent.info.size > 0 &&
                uploadTorrent.info.downloaded >= uploadTorrent.info.size &&
                !peer.uploadUnchoked) {
                QByteArray unchoke;
                unchoke.append(static_cast<char>(0));
                unchoke.append(static_cast<char>(0));
                unchoke.append(static_cast<char>(0));
                unchoke.append(static_cast<char>(1));
                unchoke.append(static_cast<char>(1));
                peer.socket->write(unchoke);
                peer.uploadUnchoked = true;
            }
            continue;
        }
        if (id == 6 && payload.size() == 12) { // Request -> serve a block
            const auto read32be = [](const char* at) {
                return (static_cast<quint32>(static_cast<quint8>(at[0])) << 24) |
                       (static_cast<quint32>(static_cast<quint8>(at[1])) << 16) |
                       (static_cast<quint32>(static_cast<quint8>(at[2])) << 8) |
                       static_cast<quint32>(static_cast<quint8>(at[3]));
            };
            serveRequest(peerId, read32be(payload.constData()),
                         read32be(payload.constData() + 4),
                         read32be(payload.constData() + 8));
            continue;
        }

        if (id == 1 && !peer.unchoked) { // unchoke -> start the pipeline
            peer.unchoked = true;
            peer.nextOffset = 0;
            peer.requested = 0;
            peer.pendingBlocks.clear();
            requestBlocks(peerId);
        } else if (id == 7 && payload.size() >= 8) { // piece
            const quint32 pieceIndex = (static_cast<quint8>(payload[0]) << 24) |
                                       (static_cast<quint8>(payload[1]) << 16) |
                                       (static_cast<quint8>(payload[2]) << 8) |
                                       static_cast<quint8>(payload[3]);
            const quint32 begin = (static_cast<quint8>(payload[4]) << 24) |
                                  (static_cast<quint8>(payload[5]) << 16) |
                                  (static_cast<quint8>(payload[6]) << 8) |
                                  static_cast<quint8>(payload[7]);
            const QByteArray blockData = payload.mid(8);
            auto& checkedTorrent = d->torrents[peer.torrentIndex];
            // A completed torrent is seeding: ignore late/unsolicited pieces.
            if (checkedTorrent.info.size > 0 &&
                checkedTorrent.info.downloaded >= checkedTorrent.info.size) {
                peer.requested = qMax(0, peer.requested - 1);
                continue;
            }
            if (pieceIndex >= checkedTorrent.meta.pieceHashes.size()) {
                peer.socket->abort();
                return;
            }
            peer.requested = qMax(0, peer.requested - 1);
            auto& torrent = d->torrents[peer.torrentIndex];
            // A piece already verified by another peer is not needed. Late
            // blocks for it must not be counted as fresh progress either.
            if (pieceIndex < static_cast<quint32>(torrent.have.size()) &&
                torrent.have[static_cast<int>(pieceIndex)]) {
                requestBlocks(peerId);
                continue;
            }
            peer.pendingBlocks.insert(static_cast<int>(begin), blockData);

            // Track in-flight blocks for this piece only; actual progress is
            // counted once the piece passes its hash check (below).
            auto& seen = torrent.receivedBlocks[static_cast<int>(pieceIndex)];
            seen.insert(static_cast<int>(begin));
            const int pieceLength = static_cast<int>(torrent.meta.pieceLength);
            const qint64 pieceStart = static_cast<qint64>(pieceIndex) * pieceLength;
            const int expectedLength = static_cast<int>(
                qMin<qint64>(pieceLength, torrent.info.size - pieceStart));

            int received = 0;
            for (auto it = peer.pendingBlocks.constBegin(); it != peer.pendingBlocks.constEnd(); ++it) {
                received += it.value().size();
            }
            if (received >= expectedLength) {
                QByteArray assembled;
                assembled.reserve(expectedLength);
                for (auto it = peer.pendingBlocks.constBegin(); it != peer.pendingBlocks.constEnd(); ++it) {
                    assembled.append(it.value());
                }
                assembled.resize(expectedLength);
                const auto digestArray = tortor::crypto::Sha1::hash(toSpan(assembled));
                const QByteArray digest(reinterpret_cast<const char*>(digestArray.data()),
                                        static_cast<int>(digestArray.size()));
                const QByteArray expected = QByteArray::fromStdString(
                    torrent.meta.pieceHashes[pieceIndex]);
                if (digest == expected) {
                    // Only a verified, written piece counts as progress. Counting
                    // arriving blocks instead lets duplicates from newly
                    // connected peers push `downloaded` past `size` early.
                    if (!torrent.have[static_cast<int>(pieceIndex)]) {
                        torrent.have[static_cast<int>(pieceIndex)] = true;
                        torrent.info.downloaded += expectedLength;
                    }
                    writeBlock(peer.torrentIndex, static_cast<int>(pieceIndex), 0, assembled);
                    broadcastHave(peer.torrentIndex, static_cast<int>(pieceIndex));
                    peer.piece = static_cast<int>(pieceIndex) + 1;
                    peer.nextOffset = 0;
                    peer.pendingBlocks.clear();
                    torrent.receivedBlocks.remove(static_cast<int>(pieceIndex));
                } else {
                    ++peer.badPieces;
                    peer.pendingBlocks.clear();
                    peer.nextOffset = 0;
                    torrent.receivedBlocks.remove(static_cast<int>(pieceIndex));
                    if (peer.badPieces >= 3) peer.socket->abort();
                }
            }
            requestBlocks(peerId);
        } else if (id == 0) { // choke
            peer.unchoked = false;
            peer.requested = 0;
        }
    }
}

void Engine::requestBlocks(quint64 peerId) {
    auto it = d->peers.find(peerId);
    if (it == d->peers.end()) return;
    auto& peer = it.value();
    if (!peer.socket || !peer.unchoked) return;
    if (peer.torrentIndex < 0 || peer.torrentIndex >= d->torrents.size()) return;

    const auto& torrent = d->torrents[peer.torrentIndex];
    if (torrent.info.size > 0 && torrent.info.downloaded >= torrent.info.size) return;
    const int pieceCount = static_cast<int>(torrent.meta.pieceHashes.size());
    // New peers start at piece 0; skip pieces another peer already verified.
    while (peer.piece < pieceCount && peer.piece < torrent.have.size() &&
           torrent.have[peer.piece]) {
        ++peer.piece;
    }
    if (peer.piece >= pieceCount) return;
    constexpr int block = 16 * 1024;
    const int pieceLength = static_cast<int>(torrent.meta.pieceLength);
    const qint64 pieceStart = static_cast<qint64>(peer.piece) * pieceLength;
    const int pieceSize = static_cast<int>(
        qMin<qint64>(pieceLength, torrent.info.size - pieceStart));

    auto append32 = [](QByteArray& message, quint32 value) {
        message.append(static_cast<char>((value >> 24) & 0xff));
        message.append(static_cast<char>((value >> 16) & 0xff));
        message.append(static_cast<char>((value >> 8) & 0xff));
        message.append(static_cast<char>(value & 0xff));
    };

    while (peer.requested < 4 && peer.nextOffset < pieceSize) {
        const int length = qMin(block, pieceSize - peer.nextOffset);
        QByteArray message;
        message.append(static_cast<char>(0));
        message.append(static_cast<char>(0));
        message.append(static_cast<char>(0));
        message.append(static_cast<char>(13));
        message.append(static_cast<char>(6));
        append32(message, static_cast<quint32>(peer.piece));
        append32(message, static_cast<quint32>(peer.nextOffset));
        append32(message, static_cast<quint32>(length));
        peer.socket->write(message);
        peer.nextOffset += length;
        ++peer.requested;
    }
}

QByteArray Engine::readBlock(int torrentIndex, int pieceIndex, int offset, int length) {
    QByteArray result;
    if (torrentIndex < 0 || torrentIndex >= d->torrents.size() || length <= 0) return result;
    const auto& torrent = d->torrents[torrentIndex];
    const qint64 globalOffset = static_cast<qint64>(pieceIndex) * torrent.meta.pieceLength + offset;
    std::vector<std::int64_t> lengths;
    lengths.reserve(torrent.meta.files.size());
    for (const auto& file : torrent.meta.files) {
        lengths.push_back(static_cast<std::int64_t>(file.length));
    }

    for (const auto& segment : tortor::storage::mapRange(lengths, globalOffset, length)) {
        const auto& file = torrent.meta.files[segment.fileIndex];
        QString path = torrent.info.savePath;
        for (const auto& part : file.path) {
            path = QDir(path).filePath(QString::fromStdString(part));
        }
        QByteArray part;
        QString error;
        if (!tortor::storage::readConfined(torrent.info.savePath, path,
                                           static_cast<qint64>(segment.offsetInFile),
                                           static_cast<qint64>(segment.length), &part, &error) ||
            part.size() != segment.length) {
            return {};
        }
        result.append(part);
    }
    return result;
}

void Engine::serveRequest(quint64 peerId, quint32 pieceIndex, quint32 begin, quint32 length) {
    auto it = d->peers.find(peerId);
    if (it == d->peers.end() || !it.value().socket) return;
    auto& peer = it.value();
    if (!peer.uploadUnchoked || length == 0 || length > 64 * 1024) return;
    if (peer.torrentIndex < 0 || peer.torrentIndex >= d->torrents.size()) return;

    auto& torrent = d->torrents[peer.torrentIndex];
    const bool complete = torrent.info.size > 0 &&
                          torrent.info.downloaded >= torrent.info.size;
    if (!complete && (pieceIndex >= static_cast<quint32>(torrent.have.size()) ||
                      !torrent.have[pieceIndex])) {
        return;
    }

    const QByteArray data = readBlock(peer.torrentIndex, static_cast<int>(pieceIndex),
                                      static_cast<int>(begin), static_cast<int>(length));
    if (data.isEmpty()) return;

    QByteArray message;
    const quint32 messageLength = static_cast<quint32>(9 + data.size());
    for (int shift = 24; shift >= 0; shift -= 8) {
        message.append(static_cast<char>((messageLength >> shift) & 0xff));
    }
    message.append(static_cast<char>(7)); // piece
    for (int shift = 24; shift >= 0; shift -= 8) {
        message.append(static_cast<char>((pieceIndex >> shift) & 0xff));
    }
    for (int shift = 24; shift >= 0; shift -= 8) {
        message.append(static_cast<char>((begin >> shift) & 0xff));
    }
    message.append(data);
    peer.socket->write(message);
    torrent.uploaded += data.size();
}

void Engine::writeBlock(int torrentIndex, int pieceIndex, int offset, const QByteArray& data) {
    if (torrentIndex < 0 || torrentIndex >= d->torrents.size()) return;
    const auto& torrent = d->torrents[torrentIndex];
    const qint64 globalOffset = static_cast<qint64>(pieceIndex) * torrent.meta.pieceLength + offset;
    std::vector<std::int64_t> lengths;
    lengths.reserve(torrent.meta.files.size());
    for (const auto& file : torrent.meta.files) {
        lengths.push_back(static_cast<std::int64_t>(file.length));
    }

    for (const auto& segment : tortor::storage::mapRange(lengths, globalOffset, data.size())) {
        const auto& file = torrent.meta.files[segment.fileIndex];
        QString path = torrent.info.savePath;
        for (const auto& part : file.path) {
            path = QDir(path).filePath(QString::fromStdString(part));
        }
        QString writeError;
        if (!tortor::storage::writeConfined(torrent.info.savePath, path,
                                            static_cast<qint64>(segment.offsetInFile),
                                            data.mid(static_cast<int>(segment.offsetInRange),
                                                     static_cast<int>(segment.length)),
                                            &writeError)) {
            emit message(QStringLiteral("Block write rejected: %1").arg(writeError));
        }
    }
}

