#include "ui/mainwindow.hpp"

#include "engine/engine.hpp"
#include "ui/addtorrentdialog.hpp"
#include "ui/settingsdialog.hpp"
#include "ui/theme.hpp"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QColor>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFontMetrics>
#include <QHeaderView>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QMenu>
#include <QMessageBox>
#include <QMetaObject>
#include <QPalette>
#include <QSettings>
#include <QShortcut>
#include <QSortFilterProxyModel>
#include <QStatusBar>
#include <QSplitter>
#include <QStandardPaths>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QTableView>
#include <QThread>
#include <QToolBar>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("TorTor - private BitTorrent client"));
    resize(1200, 760);
    setAcceptDrops(true);
    setWindowIcon(tortor::ui::theme::appIcon());

    thread_ = new QThread(this);
    engine_ = new Engine();
    engine_->moveToThread(thread_);
    connect(thread_, &QThread::finished, engine_, &QObject::deleteLater);
    connect(engine_, &Engine::snapshot, this, &MainWindow::onSnapshot);
    connect(engine_, &Engine::detail, this, &MainWindow::onDetail);
    connect(engine_, &Engine::message, this, &MainWindow::onMessage);
    connect(engine_, &Engine::leakResult, this, &MainWindow::onLeakResult);
    thread_->start();
    QMetaObject::invokeMethod(engine_, "initialize", Qt::QueuedConnection);

    buildUi();
}

void MainWindow::openTorrentPath(const QString& pathOrMagnet) {
    auto* dialog = new AddTorrentDialog(this);
    configureAddDialog(dialog);
    if (pathOrMagnet.startsWith(QStringLiteral("magnet:"), Qt::CaseInsensitive)) {
        dialog->setMagnet(pathOrMagnet);
    } else {
        dialog->setTorrentFile(pathOrMagnet);
    }
    dialog->show();
    raise();
    activateWindow();
}

MainWindow::~MainWindow() {
    QMetaObject::invokeMethod(engine_, "shutdown", Qt::BlockingQueuedConnection);
    thread_->quit();
    thread_->wait(2000);
}

void MainWindow::buildUi() {
    auto* toolbar = addToolBar(QStringLiteral("Main"));
    toolbar->setMovable(false);
    auto* addAction = toolbar->addAction(QStringLiteral("+ Add torrent"));
    connect(addAction, &QAction::triggered, this, &MainWindow::openAddDialog);
    auto* demoAction = toolbar->addAction(QStringLiteral("Demo"));
    connect(demoAction, &QAction::triggered, this, &MainWindow::addDemo);
    auto* settingsAction = toolbar->addAction(QStringLiteral("Settings"));
    connect(settingsAction, &QAction::triggered, this, &MainWindow::openSettings);
    auto* leakAction = toolbar->addAction(QStringLiteral("Leak test"));
    connect(leakAction, &QAction::triggered, engine_, &Engine::checkLeak);
    toolbar->addSeparator();
    auto* pauseAction = toolbar->addAction(QStringLiteral("Pause / Resume"));
    connect(pauseAction, &QAction::triggered, this, [this]() {
        const QString id = selectedId();
        if (id.isEmpty()) return;
        int row = model_->rowForId(id);
        if (row >= 0) {
            const bool paused = model_->infoAt(row).paused;
            QMetaObject::invokeMethod(engine_, "setPaused", Qt::QueuedConnection,
                                      Q_ARG(QString, id), Q_ARG(bool, !paused));
        }
    });
    auto* stopSeedingAction = toolbar->addAction(QStringLiteral("Stop seeding"));
    connect(stopSeedingAction, &QAction::triggered, this, &MainWindow::stopSeeding);
    auto* removeAction = toolbar->addAction(QStringLiteral("Remove"));
    connect(removeAction, &QAction::triggered, this, &MainWindow::removeSelected);
    auto* detailsAction = toolbar->addAction(QStringLiteral("Details"));
    detailsAction->setCheckable(true);
    detailsAction->setChecked(true);
    connect(detailsAction, &QAction::toggled, this, [this](bool visible) {
        if (detailTabs_) detailTabs_->setVisible(visible);
    });
    auto* themeAction = toolbar->addAction(QStringLiteral("Light / Dark"));
    connect(themeAction, &QAction::triggered, this, &MainWindow::toggleTheme);
    toolbar->addSeparator();

    search_ = new QLineEdit(this);
    search_->setPlaceholderText(QStringLiteral("Search torrents..."));
    search_->setClearButtonEnabled(true);
    toolbar->addWidget(search_);
    statusFilter_ = new QComboBox(this);
    statusFilter_->addItems({QStringLiteral("All"), QStringLiteral("Downloading"),
        QStringLiteral("Seeding"), QStringLiteral("Paused"), QStringLiteral("Stopped"),
        QStringLiteral("Errors")});
    toolbar->addWidget(statusFilter_);
    connect(search_, &QLineEdit::textChanged, this, &MainWindow::applyFilters);
    connect(statusFilter_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::applyFilters);

    auto* central = new QWidget(this);
    auto* centralLayout = new QVBoxLayout(central);
    auto* splitter = new QSplitter(Qt::Horizontal, central);

    auto* sidebarPane = new QWidget(splitter);
    sidebarPane->setObjectName(QStringLiteral("sidebarPane"));
    auto* sidebarLayout = new QVBoxLayout(sidebarPane);
    sidebarLayout->setContentsMargins(0, 0, 0, 0);
    sidebarLayout->setSpacing(0);

    auto* brand = new QLabel(sidebarPane);
    brand->setPixmap(tortor::ui::theme::emblem(44));
    brand->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    brand->setContentsMargins(0, 10, 0, 0);
    auto* brandTitle = new QLabel(QStringLiteral("TorTor"), sidebarPane);
    brandTitle->setObjectName(QStringLiteral("brandTitle"));
    brandTitle->setAlignment(Qt::AlignHCenter);
    auto* brandSub = new QLabel(QStringLiteral("PRIVATE TORRENT CLIENT"), sidebarPane);
    brandSub->setObjectName(QStringLiteral("brandSub"));
    brandSub->setAlignment(Qt::AlignHCenter);
    sidebarLayout->addWidget(brand);
    sidebarLayout->addWidget(brandTitle);
    sidebarLayout->addWidget(brandSub);

    sidebar_ = new QListWidget(sidebarPane);
    sidebar_->setMaximumWidth(210);
    sidebar_->setFrameShape(QFrame::NoFrame);
    sidebar_->addItems({QStringLiteral("All"), QStringLiteral("Downloading"),
        QStringLiteral("Seeding"), QStringLiteral("Paused"), QStringLiteral("Stopped"),
        QStringLiteral("Errors"), QStringLiteral("--- Categories ---"),
        QStringLiteral("Uncategorized"), QStringLiteral("Linux"), QStringLiteral("Documents"),
        QStringLiteral("Video"), QStringLiteral("Other"), QStringLiteral("Watched")});
    sidebar_->setCurrentRow(0);
    connect(sidebar_, &QListWidget::currentTextChanged, this, [this](const QString& text) {
        const QStringList statuses{QStringLiteral("All"), QStringLiteral("Downloading"),
            QStringLiteral("Seeding"), QStringLiteral("Paused"), QStringLiteral("Stopped"),
            QStringLiteral("Errors")};
        if (statuses.contains(text)) statusFilter_->setCurrentText(text);
    });
    sidebarLayout->addWidget(sidebar_);

    auto* right = new QWidget(splitter);
    auto* rightLayout = new QVBoxLayout(right);
    model_ = new TorrentModel(right);
    proxy_ = new QSortFilterProxyModel(right);
    proxy_->setSourceModel(model_);
    table_ = new QTableView(right);
    table_->setModel(proxy_);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table_->setAlternatingRowColors(true);
    table_->setSortingEnabled(true);
    table_->setDragDropMode(QAbstractItemView::InternalMove);
    table_->setDefaultDropAction(Qt::MoveAction);
    table_->setItemDelegateForColumn(TorrentModel::Done, new ProgressDelegate(table_));
    table_->horizontalHeader()->setSectionResizeMode(TorrentModel::Name, QHeaderView::Interactive);
    connect(table_->horizontalHeader(), &QHeaderView::sectionDoubleClicked, this,
            [this](int section) {
        // Double-clicking a header divider fits that column to its content,
        // like Explorer/uTorrent "optimal width".
        table_->horizontalHeader()->setSectionResizeMode(section, QHeaderView::Interactive);
        const QFontMetrics metrics(table_->font());
        int width = metrics.horizontalAdvance(
            table_->model()->headerData(section, Qt::Horizontal).toString()) + 28;
        for (int row = 0; row < table_->model()->rowCount(); ++row) {
            const QString text = table_->model()
                ->data(table_->model()->index(row, section)).toString();
            width = qMax(width, metrics.horizontalAdvance(text) + 28);
        }
        table_->setColumnWidth(section, qBound(40, width, 900));
    });
    table_->setColumnWidth(TorrentModel::Number, 48);
    table_->verticalHeader()->hide();

    // Restore saved column widths / order / sort indicator.
    QSettings uiSettings(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
                             + QStringLiteral("/ui.ini"),
                         QSettings::IniFormat);
    torrentSubfolder_ = uiSettings.value(QStringLiteral("torrentSubfolder"), true).toBool();
    allowLan_ = uiSettings.value(QStringLiteral("allowLan"), false).toBool();
    const QVariantMap storedDefaults = uiSettings.value(QStringLiteral("categoryDefaults")).toMap();
    for (auto it = storedDefaults.constBegin(); it != storedDefaults.constEnd(); ++it) {
        categoryDefaults_.insert(it.key(), it.value().toString());
    }
    darkTheme_ = uiSettings.value(QStringLiteral("darkTheme"), true).toBool();
    tortor::ui::theme::apply(*qApp, darkTheme_);
    const QByteArray savedHeader = uiSettings.value(QStringLiteral("headerState")).toByteArray();
    if (!savedHeader.isEmpty()) {
        table_->horizontalHeader()->restoreState(savedHeader);
    }
    if (table_->columnWidth(TorrentModel::Done) < 100) {
        table_->setColumnWidth(TorrentModel::Done, 110);
    }
    proxy_->sort(TorrentModel::Number, Qt::AscendingOrder);
    table_->horizontalHeader()->setSortIndicator(TorrentModel::Number, Qt::AscendingOrder);
    connect(proxy_, &QAbstractItemModel::rowsMoved, this, [this]() {
        QStringList ids;
        for (int row = 0; row < proxy_->rowCount(); ++row) {
            const QModelIndex source = proxy_->mapToSource(proxy_->index(row, 0));
            const QString id = model_->idAt(source.row());
            if (!id.isEmpty()) ids.push_back(id);
        }
        if (!ids.isEmpty()) {
            QMetaObject::invokeMethod(engine_, "reorderTorrents", Qt::QueuedConnection,
                                      Q_ARG(QStringList, ids));
        }
    });
    table_->setContextMenuPolicy(Qt::CustomContextMenu);

    detailTabs_ = new QTabWidget(right);
    generalLabel_ = new QLabel(detailTabs_);
    generalLabel_->setWordWrap(true);
    generalLabel_->setAlignment(Qt::AlignTop);
    filesTree_ = new QTreeWidget(detailTabs_);
    filesTree_->setHeaderLabels({QStringLiteral("File"), QStringLiteral("Size"), QStringLiteral("Priority")});
    peersList_ = new QListWidget(detailTabs_);
    trackersList_ = new QListWidget(detailTabs_);
    speedLabel_ = new QLabel(detailTabs_);
    speedLabel_->setWordWrap(true);
    detailTabs_->addTab(generalLabel_, QStringLiteral("General"));
    detailTabs_->addTab(filesTree_, QStringLiteral("Files"));
    detailTabs_->addTab(peersList_, QStringLiteral("Peers"));
    detailTabs_->addTab(trackersList_, QStringLiteral("Trackers"));
    detailTabs_->addTab(speedLabel_, QStringLiteral("Speed"));

    auto* detailSplitter = new QSplitter(Qt::Vertical, right);
    detailSplitter->addWidget(table_);
    detailSplitter->addWidget(detailTabs_);
    detailSplitter->setStretchFactor(0, 3);
    detailSplitter->setStretchFactor(1, 2);
    rightLayout->addWidget(detailSplitter);
    splitter->addWidget(sidebarPane);
    splitter->addWidget(right);
    splitter->setStretchFactor(1, 4);
    centralLayout->addWidget(splitter);

    privacyLabel_ = new QLabel(central);
    trafficLabel_ = new QLabel(central);
    statusBar()->addWidget(privacyLabel_, 1);
    statusBar()->addPermanentWidget(trafficLabel_);
    setCentralWidget(central);

    connect(table_, &QTableView::customContextMenuRequested, this, &MainWindow::showContextMenu);
    connect(table_->selectionModel(), &QItemSelectionModel::currentChanged,
            this, &MainWindow::selectionChanged);
    connect(table_, &QTableView::doubleClicked, this, [this](const QModelIndex&) {
        pauseSelected(); // double-click a torrent to start/stop it
    });

    tray_ = new QSystemTrayIcon(tortor::ui::theme::appIcon(), this);
    auto* trayMenu = new QMenu(this);
    trayMenu->addAction(QStringLiteral("Show window"), this, &QWidget::showNormal);
    trayMenu->addAction(QStringLiteral("Add torrent"), this, &MainWindow::openAddDialog);
    trayMenu->addAction(QStringLiteral("Run leak test"), engine_, &Engine::checkLeak);
    trayMenu->addSeparator();
    trayMenu->addAction(QStringLiteral("Quit"), qApp, &QCoreApplication::quit);
    tray_->setContextMenu(trayMenu);
    tray_->show();
    connect(tray_, &QSystemTrayIcon::activated, this, &MainWindow::trayActivated);

    auto* openShortcut = new QShortcut(QKeySequence::Open, this);
    connect(openShortcut, &QShortcut::activated, this, &MainWindow::openAddDialog);
    auto* deleteShortcut = new QShortcut(QKeySequence::Delete, this);
    connect(deleteShortcut, &QShortcut::activated, this, &MainWindow::removeSelected);
    auto* spaceShortcut = new QShortcut(QKeySequence(QStringLiteral("Space")), this);
    connect(spaceShortcut, &QShortcut::activated, this, [this]() {
        const QString id = selectedId();
        if (id.isEmpty()) return;
        const int row = model_->rowForId(id);
        if (row >= 0) {
            QMetaObject::invokeMethod(engine_, "setPaused", Qt::QueuedConnection,
                Q_ARG(QString, id), Q_ARG(bool, !model_->infoAt(row).paused));
        }
    });
}

QString MainWindow::selectedId() const {
    const QModelIndex index = proxy_->mapToSource(table_->currentIndex());
    return model_->idAt(index.row());
}

QString MainWindow::defaultFolderFor(const QString& category) const {
    const QString configured = categoryDefaults_.value(category);
    if (!configured.isEmpty()) return configured;
    return QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
}

void MainWindow::persistCategoryDefaults() {
    QSettings settings(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
                           + QStringLiteral("/ui.ini"),
                       QSettings::IniFormat);
    QVariantMap map;
    for (auto it = categoryDefaults_.constBegin(); it != categoryDefaults_.constEnd(); ++it) {
        map.insert(it.key(), it.value());
    }
    settings.setValue(QStringLiteral("categoryDefaults"), map);
    settings.sync();
}

void MainWindow::fitNameColumn() {
    const QFontMetrics metrics(table_->font());
    int width = metrics.horizontalAdvance(
        table_->model()->headerData(TorrentModel::Name, Qt::Horizontal).toString()) + 32;
    for (int row = 0; row < table_->model()->rowCount(); ++row) {
        const QString text = table_->model()->data(
            table_->model()->index(row, TorrentModel::Name)).toString();
        width = qMax(width, metrics.horizontalAdvance(text) + 32);
    }
    const int desired = qBound(160, width, 2400);
    // Grow to show the full title, but never shrink a width the user chose.
    if (table_->columnWidth(TorrentModel::Name) < desired) {
        table_->setColumnWidth(TorrentModel::Name, desired);
    }
}

void MainWindow::onSnapshot(const QVector<TorrentInfo>& torrents, const NetInfo& net) {
    allRows_ = torrents;
    currentNet_ = net;
    applyFilters();
    fitNameColumn();

    const QString shield = net.killSwitchTripped ? QStringLiteral("!!")
        : (net.proxyEnabled ? QStringLiteral("OK") : QStringLiteral("--"));
    privacyLabel_->setText(QStringLiteral("%1  %2  |  Kill switch: %3  |  MSE: %4  |  DHT: %5")
        .arg(shield, net.statusText,
             net.killSwitchTripped ? QStringLiteral("TRIPPED")
                                   : (net.killSwitchArmed ? QStringLiteral("ARMED")
                                                          : QStringLiteral("OFF")),
             net.encryption ? QStringLiteral("on") : QStringLiteral("off"),
             net.dhtEnabled ? QStringLiteral("on") : QStringLiteral("off")));

    double down = 0;
    double up = 0;
    qint64 totalSize = 0;
    qint64 totalDone = 0;
    for (const auto& row : torrents) {
        down += row.downSpeed;
        up += row.upSpeed;
        totalSize += row.size;
        totalDone += row.downloaded;
    }
    speedHistory_.push_back(down);
    if (speedHistory_.size() > 24) speedHistory_.removeFirst();
    QString bar;
    for (const double value : speedHistory_) {
        const int level = qBound(0, static_cast<int>(value / 4096), 8);
        bar += QStringLiteral(" |") + QString(level, QChar(0x2588)) +
               QString(8 - level, QChar(' ')) + QStringLiteral("|");
    }
    speedLabel_->setText(QStringLiteral("Download history (last 24 s):\n%1\n\nCurrent: %2 down / %3 up")
        .arg(bar)
        .arg(static_cast<int>(down))
        .arg(static_cast<int>(up)));
    const int overallPercent = totalSize > 0
        ? static_cast<int>(100.0 * static_cast<double>(totalDone) / totalSize) : 0;
    trafficLabel_->setText(QStringLiteral("Overall %1%   D %2 B/s   U %3 B/s")
        .arg(overallPercent).arg(static_cast<int>(down)).arg(static_cast<int>(up)));
}

void MainWindow::applyFilters() {
    const QString text = search_->text().trimmed();
    const QString status = statusFilter_->currentText();
    QVector<TorrentInfo> filtered;
    for (const auto& row : allRows_) {
        if (!text.isEmpty() && !row.name.contains(text, Qt::CaseInsensitive)) continue;
        const bool stopped = row.seedingStopped || row.status == QStringLiteral("Stopped");
        const bool error = row.status == QStringLiteral("Error") ||
                           row.status == QStringLiteral("Folder missing") ||
                           row.status == QStringLiteral("Kill switch tripped") ||
                           row.status.startsWith(QStringLiteral("Tracker error"));
        const bool matches =
            status == QStringLiteral("All") ||
            (status == QStringLiteral("Downloading") && !row.paused &&
             row.status == QStringLiteral("Downloading")) ||
            (status == QStringLiteral("Seeding") && row.status == QStringLiteral("Seeding")) ||
            (status == QStringLiteral("Paused") && row.paused && !stopped && !error) ||
            (status == QStringLiteral("Stopped") && stopped) ||
            (status == QStringLiteral("Errors") && error);
        if (!matches) continue;
        const QString sidebarText = sidebar_->currentItem() ? sidebar_->currentItem()->text()
                                                           : QStringLiteral("All");
        const QStringList categories{QStringLiteral("Uncategorized"), QStringLiteral("Linux"),
            QStringLiteral("Documents"), QStringLiteral("Video"), QStringLiteral("Other"),
            QStringLiteral("Watched")};
        if (categories.contains(sidebarText) && row.category != sidebarText) continue;
        filtered.push_back(row);
    }
    model_->setRows(filtered);
}

void MainWindow::selectionChanged(const QModelIndex&, const QModelIndex&) {
    const QString id = selectedId();
    if (id.isEmpty()) return;
    const int row = model_->rowForId(id);
    if (row < 0) return;
    const auto info = model_->infoAt(row);
    auto humanSize = [](qint64 bytes) {
        if (bytes < 1024) return QStringLiteral("%1 B").arg(bytes);
        if (bytes < 1024LL * 1024) return QStringLiteral("%1 KiB").arg(bytes / 1024);
        if (bytes < 1024LL * 1024 * 1024)
            return QStringLiteral("%1 MiB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
        return QStringLiteral("%1 GiB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
    };
    auto humanSpeed = [](double value) {
        if (value < 1) return QStringLiteral("0 B/s");
        if (value < 1024) return QStringLiteral("%1 B/s").arg(static_cast<int>(value));
        if (value < 1024 * 1024)
            return QStringLiteral("%1 KiB/s").arg(value / 1024.0, 0, 'f', 1);
        return QStringLiteral("%1 MiB/s").arg(value / (1024.0 * 1024.0), 0, 'f', 2);
    };
    generalLabel_->setText(QStringLiteral(
        "Name: %1\nInfo-hash: %2\nStatus: %3\nSave path: %4\nCategory: %5\n\n"
        "Progress: %6%  (ETA: %7)\nDownloaded: %8 / %9\nUploaded: %10\n"
        "Ratio: %11\nDown: %12   Up: %13\nPeers: %14\nPriority: %15\n\nError: %16")
        .arg(info.name, info.infoHash, info.status, info.savePath, info.category)
        .arg(info.progress * 100.0, 0, 'f', 1)
        .arg(info.eta < 0 ? QStringLiteral("-") : QStringLiteral("%1 s").arg(info.eta))
        .arg(humanSize(info.downloaded), humanSize(info.size), humanSize(info.uploaded))
        .arg(info.ratio, 0, 'f', 2)
        .arg(humanSpeed(info.downSpeed), humanSpeed(info.upSpeed))
        .arg(info.peers).arg(info.priority).arg(info.error));
    QMetaObject::invokeMethod(engine_, "requestDetail", Qt::QueuedConnection,
                              Q_ARG(QString, id));
}

void MainWindow::onDetail(const QString&, const QVector<TorrentFileInfo>& files,
                          const QStringList& trackers, const QStringList& peers) {
    filesTree_->clear();
    for (const auto& file : files) {
        auto* item = new QTreeWidgetItem(filesTree_);
        item->setText(0, file.path);
        item->setText(1, QString::number(file.size));
        item->setText(2, QString::number(file.priority));
    }
    trackersList_->clear();
    trackersList_->addItems(trackers);
    peersList_->clear();
    peersList_->addItems(peers);
}

void MainWindow::onMessage(const QString& text) {
    statusBar()->showMessage(text, 5000);
}

void MainWindow::onLeakResult(const QString& text) {
    QMessageBox::information(this, QStringLiteral("Leak self-check"), text);
}

void MainWindow::configureAddDialog(AddTorrentDialog* dialog) {
    dialog->setCategoryDefaults(categoryDefaults_);
    dialog->setDefaultFolder(defaultFolderFor(QStringLiteral("Uncategorized")));
    connect(dialog, &AddTorrentDialog::addData, this,
            [this](const QByteArray& data, const QString& path, const QString& category,
                   bool paused) {
        QMetaObject::invokeMethod(engine_, "addTorrentData", Qt::QueuedConnection,
                                  Q_ARG(QByteArray, data), Q_ARG(QString, path),
                                  Q_ARG(QString, category), Q_ARG(bool, paused),
                                  Q_ARG(bool, false));
    });
    connect(dialog, &AddTorrentDialog::addMagnet, engine_, &Engine::addMagnet);
    connect(dialog, &AddTorrentDialog::setCategoryDefault, this,
            [this](const QString& category, const QString& folder) {
        categoryDefaults_.insert(category, folder);
        persistCategoryDefaults();
        statusBar()->showMessage(QStringLiteral("Default folder saved for %1").arg(category), 4000);
    });
}

void MainWindow::openAddDialog() {
    auto* dialog = new AddTorrentDialog(this);
    configureAddDialog(dialog);
    dialog->show();
}

void MainWindow::openSettings() {
    auto* dialog = new SettingsDialog(this);
    dialog->load(proxyEnabled_, proxyHost_, proxyPort_, proxyUser_, proxyPassword_,
                 killSwitch_, encryption_, speedMode_, downLimit_, upLimit_,
                 incompleteFolder_, moveCompletedFolder_, watchFolders_, darkTheme_,
                 torrentSubfolder_, allowLan_);
    connect(dialog, &SettingsDialog::proxyChanged, this,
            [this](bool enabled, const QString& host, int port,
                   const QString& user, const QString& password) {
        proxyEnabled_ = enabled;
        proxyHost_ = host;
        proxyPort_ = port;
        proxyUser_ = user;
        proxyPassword_ = password;
        QMetaObject::invokeMethod(engine_, "setProxy", Qt::QueuedConnection,
            Q_ARG(bool, enabled), Q_ARG(QString, host), Q_ARG(int, port),
            Q_ARG(QString, user), Q_ARG(QString, password));
    });
    connect(dialog, &SettingsDialog::killSwitchChanged, this, [this](bool value) {
        killSwitch_ = value;
        QMetaObject::invokeMethod(engine_, "setKillSwitch", Qt::QueuedConnection,
                                  Q_ARG(bool, value));
    });
    connect(dialog, &SettingsDialog::allowLanChanged, this, [this](bool value) {
        allowLan_ = value;
        QMetaObject::invokeMethod(engine_, "setAllowLan", Qt::QueuedConnection,
                                  Q_ARG(bool, value));
    });
    connect(dialog, &SettingsDialog::encryptionChanged, this, [this](bool value) {
        encryption_ = value;
    });
    connect(dialog, &SettingsDialog::speedModeChanged, this, [this](int mode) {
        speedMode_ = mode;
        QMetaObject::invokeMethod(engine_, "setSpeedMode", Qt::QueuedConnection, Q_ARG(int, mode));
    });
    connect(dialog, &SettingsDialog::limitsChanged, this, [this](int down, int up) {
        downLimit_ = down;
        upLimit_ = up;
        QMetaObject::invokeMethod(engine_, "setLimits", Qt::QueuedConnection,
                                  Q_ARG(int, down), Q_ARG(int, up));
    });
    connect(dialog, &SettingsDialog::foldersChanged, this,
            [this](const QString& incomplete, const QString& completed) {
        incompleteFolder_ = incomplete;
        moveCompletedFolder_ = completed;
        QMetaObject::invokeMethod(engine_, "setFolders", Qt::QueuedConnection,
                                  Q_ARG(QString, incomplete), Q_ARG(QString, completed));
    });
    connect(dialog, &SettingsDialog::watchFoldersChanged, this, [this](const QStringList& folders) {
        const QStringList removed = watchFolders_;
        watchFolders_ = folders;
        for (const auto& old : removed) {
            if (!folders.contains(old)) {
                QMetaObject::invokeMethod(engine_, "removeWatchFolder", Qt::QueuedConnection,
                                          Q_ARG(QString, old));
            }
        }
        for (const auto& folder : folders) {
            if (!removed.contains(folder)) {
                QMetaObject::invokeMethod(engine_, "addWatchFolder", Qt::QueuedConnection,
                                          Q_ARG(QString, folder));
            }
        }
    });
    connect(dialog, &SettingsDialog::themeChanged, this, &MainWindow::applyDarkPalette);
    connect(dialog, &SettingsDialog::torrentFolderChanged, this, [this](bool value) {
        torrentSubfolder_ = value;
        QMetaObject::invokeMethod(engine_, "setCreateTorrentFolder", Qt::QueuedConnection,
                                  Q_ARG(bool, value));
    });
    dialog->show();
}

void MainWindow::applyDarkPalette(bool dark) {
    darkTheme_ = dark;
    tortor::ui::theme::apply(*qApp, dark);
    setWindowIcon(tortor::ui::theme::appIcon());
    if (tray_) tray_->setIcon(tortor::ui::theme::appIcon());
}

void MainWindow::toggleTheme() {
    applyDarkPalette(!darkTheme_);
    QSettings uiSettings(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
                             + QStringLiteral("/ui.ini"),
                         QSettings::IniFormat);
    uiSettings.setValue(QStringLiteral("darkTheme"), darkTheme_);
    uiSettings.sync();
}

void MainWindow::addDemo() {
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    const QString name = QInputDialog::getText(this, QStringLiteral("Demo torrent"),
        QStringLiteral("Name:"), QLineEdit::Normal, QStringLiteral("ubuntu-24.04-desktop-amd64.iso"));
    if (!name.isEmpty()) {
        QMetaObject::invokeMethod(engine_, "addDemoTorrent", Qt::QueuedConnection,
                                  Q_ARG(QString, name), Q_ARG(QString, folder));
    }
}

void MainWindow::pauseSelected() {
    const QString id = selectedId();
    if (id.isEmpty()) return;
    const int row = model_->rowForId(id);
    if (row < 0) return;
    QMetaObject::invokeMethod(engine_, "setPaused", Qt::QueuedConnection,
        Q_ARG(QString, id), Q_ARG(bool, !model_->infoAt(row).paused));
}

void MainWindow::removeSelected() {
    const QString id = selectedId();
    if (id.isEmpty()) return;
    const auto answer = QMessageBox::question(this, QStringLiteral("Remove torrent"),
        QStringLiteral("Remove the torrent from the list? Choose No to also delete downloaded data."),
        QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
    if (answer == QMessageBox::Cancel) return;
    QMetaObject::invokeMethod(engine_, "removeTorrent", Qt::QueuedConnection,
        Q_ARG(QString, id), Q_ARG(bool, answer == QMessageBox::No));
}

void MainWindow::forceSelected() {
    const QString id = selectedId();
    if (!id.isEmpty()) {
        QMetaObject::invokeMethod(engine_, "forceStart", Qt::QueuedConnection, Q_ARG(QString, id));
    }
}

void MainWindow::stopSeeding() {
    const QString id = selectedId();
    if (!id.isEmpty()) {
        QMetaObject::invokeMethod(engine_, "stopSeeding", Qt::QueuedConnection,
                                  Q_ARG(QString, id));
    }
}

void MainWindow::recheckSelected() {
    const QString id = selectedId();
    if (!id.isEmpty()) {
        QMetaObject::invokeMethod(engine_, "recheck", Qt::QueuedConnection, Q_ARG(QString, id));
    }
}

void MainWindow::openFolder() {
    const QString id = selectedId();
    if (id.isEmpty()) return;
    const int row = model_->rowForId(id);
    if (row >= 0) QDesktopServices::openUrl(QUrl::fromLocalFile(model_->infoAt(row).savePath));
}

void MainWindow::moveSelected(int direction) {
    const QModelIndex index = proxy_->mapToSource(table_->currentIndex());
    const int row = index.row();
    if (row < 0) return;
    const int target = row + direction;
    if (target < 0 || target >= model_->rowCount()) return;

    QStringList ids;
    for (int i = 0; i < model_->rowCount(); ++i) {
        const QString id = model_->idAt(i);
        if (!id.isEmpty()) ids.push_back(id);
    }
    ids.swapItemsAt(row, target);
    QMetaObject::invokeMethod(engine_, "reorderTorrents", Qt::QueuedConnection,
                              Q_ARG(QStringList, ids));
}

void MainWindow::showContextMenu(const QPoint& point) {
    if (selectedId().isEmpty()) return;
    QMenu menu(this);
    menu.addAction(QStringLiteral("Move up"), this, [this]() { moveSelected(-1); });
    menu.addAction(QStringLiteral("Move down"), this, [this]() { moveSelected(1); });
    menu.addSeparator();
    menu.addAction(QStringLiteral("Pause / Resume"), this, &MainWindow::pauseSelected);
    menu.addAction(QStringLiteral("Force start"), this, &MainWindow::forceSelected);
    menu.addAction(QStringLiteral("Stop seeding"), this, &MainWindow::stopSeeding);
    menu.addAction(QStringLiteral("Recheck"), this, &MainWindow::recheckSelected);
    menu.addAction(QStringLiteral("Open folder"), this, &MainWindow::openFolder);
    menu.addSeparator();
    menu.addAction(QStringLiteral("Set download location..."), this, [this]() {
        const QString id = selectedId();
        if (id.isEmpty()) return;
        const QString path = QFileDialog::getExistingDirectory(this,
            QStringLiteral("New download location"), QString(),
            QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
        if (!path.isEmpty()) {
            QMetaObject::invokeMethod(engine_, "setLocation", Qt::QueuedConnection,
                Q_ARG(QString, id), Q_ARG(QString, path), Q_ARG(bool, false));
        }
    });
    menu.addSeparator();
    menu.addAction(QStringLiteral("Remove"), this, &MainWindow::removeSelected);
    menu.exec(table_->viewport()->mapToGlobal(point));
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls() || event->mimeData()->hasText()) event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent* event) {
    const QString defaultFolder = defaultFolderFor(QStringLiteral("Uncategorized"));
    if (event->mimeData()->hasUrls()) {
        for (const auto& url : event->mimeData()->urls()) {
            if (url.isLocalFile() && url.toLocalFile().endsWith(QStringLiteral(".torrent"))) {
                auto* dialog = new AddTorrentDialog(this);
                configureAddDialog(dialog);
                dialog->setTorrentFile(url.toLocalFile());
                dialog->show();
            } else if (url.toString().startsWith(QStringLiteral("magnet:"), Qt::CaseInsensitive)) {
                QMetaObject::invokeMethod(engine_, "addMagnet", Qt::QueuedConnection,
                    Q_ARG(QString, url.toString()), Q_ARG(QString, defaultFolder),
                    Q_ARG(QString, QStringLiteral("Uncategorized")), Q_ARG(bool, false));
            }
        }
    } else if (event->mimeData()->hasText()) {
        const QString text = event->mimeData()->text().trimmed();
        if (text.startsWith(QStringLiteral("magnet:"), Qt::CaseInsensitive)) {
            QMetaObject::invokeMethod(engine_, "addMagnet", Qt::QueuedConnection,
                Q_ARG(QString, text), Q_ARG(QString, defaultFolder),
                Q_ARG(QString, QStringLiteral("Uncategorized")), Q_ARG(bool, false));
        }
    }
    event->acceptProposedAction();
}

void MainWindow::trayActivated(QSystemTrayIcon::ActivationReason reason) {
    if (reason == QSystemTrayIcon::DoubleClick || reason == QSystemTrayIcon::Trigger) {
        if (isVisible()) hide(); else showNormal();
    }
}

void MainWindow::closeEvent(QCloseEvent* event) {
    QSettings uiSettings(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
                             + QStringLiteral("/ui.ini"),
                         QSettings::IniFormat);
    uiSettings.setValue(QStringLiteral("headerState"),
                        table_->horizontalHeader()->saveState());
    uiSettings.setValue(QStringLiteral("torrentSubfolder"), torrentSubfolder_);
    uiSettings.setValue(QStringLiteral("allowLan"), allowLan_);
    QVariantMap defaultMap;
    for (auto it = categoryDefaults_.constBegin(); it != categoryDefaults_.constEnd(); ++it) {
        defaultMap.insert(it.key(), it.value());
    }
    uiSettings.setValue(QStringLiteral("categoryDefaults"), defaultMap);
    uiSettings.setValue(QStringLiteral("darkTheme"), darkTheme_);
    uiSettings.sync();

    if (!trayNotified_ && tray_->isVisible()) {
        trayNotified_ = true;
        tray_->showMessage(QStringLiteral("TorTor"),
            QStringLiteral("Minimized to tray. Use the tray icon to quit."),
            QSystemTrayIcon::Information, 3000);
    }
    hide();
    event->ignore();
}
