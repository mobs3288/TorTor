#include "common/user_data.hpp"

#include <QDir>
#include <QFile>
#include <QStandardPaths>

namespace tortor::common {

QString userDataDir() {
    // The installer uses %LOCALAPPDATA%\TorTor, so user data must use a
    // different leaf folder or uninstalling would delete the torrent history.
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
           QStringLiteral("/TorTorData");
}

void migrateLegacyUserData() {
    const QString target = userDataDir();
    QDir().mkpath(target);
    const QString legacy = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (legacy.isEmpty() || legacy == target) return;
    for (const char* name : {"state.ini", "ui.ini"}) {
        const QString from = legacy + QStringLiteral("/") + QString::fromLatin1(name);
        const QString to = target + QStringLiteral("/") + QString::fromLatin1(name);
        if (!QFile::exists(to) && QFile::exists(from)) QFile::copy(from, to);
    }
}

} // namespace tortor::common
