#pragma once

#include "engine/types.hpp"

#include <QByteArray>
#include <QObject>
#include <QTimer>
#include <QVector>

#include <memory>

class QNetworkAccessManager;
class QNetworkReply;
class QTcpSocket;

namespace tortor::metainfo {
struct TorrentMeta;
}

struct EnginePrivate;

// Engine lives in its own QThread. All public entry points are slots so Qt
// queues calls from the GUI thread automatically.
class Engine : public QObject {
    Q_OBJECT
public:
    explicit Engine(QObject* parent = nullptr);
    ~Engine() override;

public slots:
    void initialize();
    void addTorrentData(const QByteArray& data, const QString& savePath,
                        const QString& category, bool startPaused, bool stopped = false);
    void addMagnet(const QString& magnet, const QString& savePath,
                   const QString& category, bool startPaused);
    void addDemoTorrent(const QString& name, const QString& savePath);
    void removeTorrent(const QString& id, bool removeData);
    void setPaused(const QString& id, bool paused);
    void forceStart(const QString& id);
    void stopSeeding(const QString& id);
    void setRatioTarget(double ratio);
    void recheck(const QString& id);
    void setPriority(const QString& id, int priority);
    void setLocation(const QString& id, const QString& path, bool moveFiles);
    void reorderTorrents(const QStringList& ids);
    void setProxy(bool enabled, const QString& host, int port,
                  const QString& user, const QString& password);
    void setKillSwitch(bool armed);
    void setAllowLan(bool enabled);
    void setLimits(int globalDownKib, int globalUpKib);
    void setSpeedMode(int mode);
    void setFolders(const QString& incomplete, const QString& moveCompleted);
    void setCreateTorrentFolder(bool enabled);
    void addWatchFolder(const QString& path);
    void removeWatchFolder(const QString& path);
    void requestDetail(const QString& id);
    void checkLeak();
    void shutdown();

signals:
    void snapshot(const QVector<TorrentInfo>& torrents, const NetInfo& net);
    void detail(const QString& id, const QVector<TorrentFileInfo>& files,
                const QStringList& trackers, const QStringList& peers);
    void message(const QString& text);
    void leakResult(const QString& text);

private slots:
    void tick();
    void onTrackerFinished(QNetworkReply* reply);
    void onPeerConnected();
    void onPeerReadyRead();
    void onPeerDisconnected();
    void onPeerError();

private:
    void verifyEgress();
    void onProxyVerified();
    void onProxyFailed();
    void publish();
    void saveState();
    void loadState();
    void announce(int index);
    void addPeersFromCompact(int index, const QByteArray& compact);
    void broadcastHave(int torrentIndex, int pieceIndex);
    void startPeer(int torrentIndex, const QString& host, quint16 port);
    void processPeerData(quint64 peerId);
    void requestBlocks(quint64 peerId);
    void writeBlock(int torrentIndex, int pieceIndex, int offset, const QByteArray& data);
    QByteArray readBlock(int torrentIndex, int pieceIndex, int offset, int length);
    void serveRequest(quint64 peerId, quint32 pieceIndex, quint32 begin, quint32 length);

    std::unique_ptr<EnginePrivate> d;
    QTimer timer_;
};
