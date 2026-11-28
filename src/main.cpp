#include "ui/mainwindow.hpp"
#include "ui/theme.hpp"

#include <QApplication>
#include <QCoreApplication>
#include <QStringList>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("TorTor"));
    QCoreApplication::setOrganizationName(QStringLiteral("TorTor"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.2.0"));
    tortor::ui::theme::apply(app, true); // dark theme is the primary theme

    MainWindow window;
    window.show();

    // Allows .torrent file associations and command-line testing.
    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i) {
        const QString arg = args[i];
        if (arg.endsWith(QStringLiteral(".torrent"), Qt::CaseInsensitive) ||
            arg.startsWith(QStringLiteral("magnet:"), Qt::CaseInsensitive)) {
            window.openTorrentPath(arg);
            break;
        }
    }
    return app.exec();
}
