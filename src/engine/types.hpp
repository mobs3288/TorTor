#pragma once

#include <QMetaType>
#include <QString>
#include <QVector>

#include <cstdint>

struct TorrentInfo {
    QString id;
    QString name;
    QString status;
    QString savePath;
    QString category;
    QString error;
    QString infoHash;
    double progress{0.0};
    double ratio{0.0};
    qint64 size{0};
    qint64 downloaded{0};
    qint64 uploaded{0};
    double downSpeed{0.0};
    double upSpeed{0.0};
    int peers{0};
    int eta{-1};
    int priority{1};
    bool paused{false};
    bool forceStarted{false};
    bool seedingStopped{false};
};
Q_DECLARE_METATYPE(TorrentInfo)
Q_DECLARE_METATYPE(QVector<TorrentInfo>)

struct TorrentFileInfo {
    QString path;
    qint64 size{0};
    int priority{1};
};
Q_DECLARE_METATYPE(TorrentFileInfo)
Q_DECLARE_METATYPE(QVector<TorrentFileInfo>)

struct NetInfo {
    bool proxyEnabled{false};
    bool proxyConnected{false};
    bool killSwitchArmed{true};
    bool killSwitchTripped{false};
    bool encryption{true};
    bool dhtEnabled{false};
    bool pexEnabled{false};
    QString proxyHost;
    QString statusText{QStringLiteral("No proxy configured")};
    QString speedMode{QStringLiteral("Maximum privacy")};
};
Q_DECLARE_METATYPE(NetInfo)
