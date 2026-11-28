#pragma once

#include "engine/types.hpp"
#include "ui/torrentmodel.hpp"

#include <QMainWindow>
#include <QMap>
#include <QSystemTrayIcon>
#include <QVector>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QSortFilterProxyModel;
class QSplitter;
class QTableView;
class QTabWidget;
class QThread;
class QTreeWidget;
class Engine;
class AddTorrentDialog;
class SettingsDialog;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // Opens the Add dialog pre-filled from a .torrent path or magnet: URI.
    void openTorrentPath(const QString& pathOrMagnet);

protected:
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void onSnapshot(const QVector<TorrentInfo>& torrents, const NetInfo& net);
    void onDetail(const QString& id, const QVector<TorrentFileInfo>& files,
                  const QStringList& trackers, const QStringList& peers);
    void onMessage(const QString& text);
    void onLeakResult(const QString& text);
    void openAddDialog();
    void openSettings();
    void addDemo();
    void pauseSelected();
    void removeSelected();
    void forceSelected();
    void stopSeeding();
    void toggleTheme();
    void recheckSelected();
    void openFolder();
    void showContextMenu(const QPoint& point);
    void moveSelected(int direction);
    void applyFilters();
    void selectionChanged(const QModelIndex& current, const QModelIndex& previous);
    void trayActivated(QSystemTrayIcon::ActivationReason reason);

private:
    void buildUi();
    void applyDarkPalette(bool dark);
    void fitNameColumn();
    QString defaultFolderFor(const QString& category) const;
    void persistCategoryDefaults();
    void configureAddDialog(AddTorrentDialog* dialog);
    QString selectedId() const;

    Engine* engine_{nullptr};
    QThread* thread_{nullptr};
    TorrentModel* model_{nullptr};
    QSortFilterProxyModel* proxy_{nullptr};
    QTableView* table_{nullptr};
    QLineEdit* search_{nullptr};
    QComboBox* statusFilter_{nullptr};
    QListWidget* sidebar_{nullptr};
    QTabWidget* detailTabs_{nullptr};
    QLabel* generalLabel_{nullptr};
    QTreeWidget* filesTree_{nullptr};
    QListWidget* peersList_{nullptr};
    QListWidget* trackersList_{nullptr};
    QLabel* speedLabel_{nullptr};
    QLabel* privacyLabel_{nullptr};
    QLabel* trafficLabel_{nullptr};
    QSystemTrayIcon* tray_{nullptr};

    QVector<TorrentInfo> allRows_;
    NetInfo currentNet_;
    QVector<double> speedHistory_;
    int downLimit_{0};
    int upLimit_{0};
    QString incompleteFolder_;
    QString moveCompletedFolder_;
    QStringList watchFolders_;
    QMap<QString, QString> categoryDefaults_;
    bool darkTheme_{false};
    bool torrentSubfolder_{true};
    bool allowLan_{false};
    bool proxyEnabled_{false};
    QString proxyHost_{QStringLiteral("127.0.0.1")};
    int proxyPort_{1080};
    QString proxyUser_;
    QString proxyPassword_;
    bool killSwitch_{true};
    bool encryption_{true};
    int speedMode_{0};
    bool trayNotified_{false};
};
