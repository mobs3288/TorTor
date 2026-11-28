#include "common/user_data.hpp"
#include "ui/mainwindow.hpp"
#include "ui/theme.hpp"

#include <QApplication>
#include <QByteArray>
#include <QCryptographicHash>
#include <QLocalServer>
#include <QLocalSocket>
#include <QStandardPaths>
#include <QStringList>

namespace {

// Per-user pipe name: settings live in the user's local data directory, so
// hashing it keeps separate Windows users from sharing one instance.
QString instanceServerName() {
    const QString dataLocation =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const QByteArray digest =
        QCryptographicHash::hash(dataLocation.toUtf8(), QCryptographicHash::Sha256);
    return QStringLiteral("TorTor-") + QString::fromLatin1(digest.toHex().left(16));
}

QStringList torrentArguments(const QCoreApplication& app) {
    QStringList requests;
    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i) {
        const QString& arg = args[i];
        if (arg.endsWith(QStringLiteral(".torrent"), Qt::CaseInsensitive) ||
            arg.startsWith(QStringLiteral("magnet:"), Qt::CaseInsensitive)) {
            requests.append(arg);
        }
    }
    return requests;
}

void sendRequests(const QString& serverName, const QStringList& requests) {
    QLocalSocket client;
    client.connectToServer(serverName, QLocalSocket::WriteOnly);
    if (!client.waitForConnected(300)) return;

    // An empty line means "just bring the existing window to the front".
    client.write("\n", 1);
    for (const QString& request : requests) {
        client.write(request.toUtf8());
        client.write("\n", 1);
    }
    client.flush();
    client.waitForBytesWritten(300);
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("TorTor"));
    QCoreApplication::setOrganizationName(QStringLiteral("TorTor"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.2.10"));
    tortor::common::migrateLegacyUserData();
    tortor::ui::theme::apply(app, true); // dark theme is the primary theme

    const QStringList requests = torrentArguments(app);
    const QString serverName = instanceServerName();

    // A second launch hands its arguments to the running instance and exits.
    QLocalSocket probe;
    probe.connectToServer(serverName, QLocalSocket::WriteOnly);
    if (probe.waitForConnected(300)) {
        probe.close();
        sendRequests(serverName, requests);
        return 0;
    }

    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!server.listen(serverName)) {
        // Clean up an endpoint left behind by a crashed instance and retry.
        QLocalServer::removeServer(serverName);
        if (!server.listen(serverName)) {
            sendRequests(serverName, requests);
            return 0;
        }
    }

    MainWindow window;
    window.show();
    for (const QString& request : requests) {
        window.openTorrentPath(request);
    }

    QObject::connect(&server, &QLocalServer::newConnection, &app, [&server, &window]() {
        while (QLocalSocket* client = server.nextPendingConnection()) {
            QObject::connect(client, &QLocalSocket::readyRead, client,
                             [client, &window, buffer = QByteArray()]() mutable {
                                 buffer += client->readAll();
                                 int newline = buffer.indexOf('\n');
                                 while (newline != -1) {
                                     const QString request =
                                         QString::fromUtf8(buffer.constData(), newline);
                                     buffer.remove(0, newline + 1);
                                     window.show();
                                     window.raise();
                                     window.activateWindow();
                                     if (!request.isEmpty()) {
                                         window.openTorrentPath(request);
                                     }
                                     newline = buffer.indexOf('\n');
                                 }
                             });
            QObject::connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
        }
    });

    return app.exec();
}
