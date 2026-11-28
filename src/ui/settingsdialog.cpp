#include "ui/settingsdialog.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

namespace {
QSpinBox* kibSpin(QWidget* parent) {
    auto* spin = new QSpinBox(parent);
    spin->setRange(0, 1000000);
    spin->setSuffix(QStringLiteral(" KiB/s"));
    return spin;
}

QLineEdit* folderEdit(QWidget* parent) {
    auto* edit = new QLineEdit(parent);
    edit->setPlaceholderText(QStringLiteral("(none)"));
    return edit;
}

QHBoxLayout* folderRow(QLineEdit* edit, QWidget* parent, const QString& title) {
    auto* row = new QHBoxLayout;
    row->addWidget(edit);
    auto* button = new QPushButton(QStringLiteral("Browse..."), parent);
    row->addWidget(button);
    QObject::connect(button, &QPushButton::clicked, button, [edit, button, title]() {
        const QString path = QFileDialog::getExistingDirectory(button, title, edit->text(),
            QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
        if (!path.isEmpty()) edit->setText(path);
    });
    return row;
}
} // namespace

SettingsDialog::SettingsDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("Settings"));
    resize(720, 620);
    auto* outer = new QVBoxLayout(this);
    auto* tabs = new QTabWidget(this);

    // Connection
    auto* connection = new QWidget(tabs);
    auto* connectionLayout = new QVBoxLayout(connection);
    auto* proxyBox = new QGroupBox(QStringLiteral("Proxy"), connection);
    auto* proxyLayout = new QFormLayout(proxyBox);
    proxyEnabled_ = new QCheckBox(QStringLiteral("Enable SOCKS5 proxy (all traffic)"), proxyBox);
    proxyLayout->addRow(proxyEnabled_);
    proxyHost_ = new QLineEdit(proxyBox);
    proxyPort_ = new QSpinBox(proxyBox);
    proxyPort_->setRange(1, 65535);
    proxyPort_->setValue(1080);
    proxyLayout->addRow(QStringLiteral("Host:"), proxyHost_);
    proxyLayout->addRow(QStringLiteral("Port:"), proxyPort_);
    proxyUser_ = new QLineEdit(proxyBox);
    proxyPassword_ = new QLineEdit(proxyBox);
    proxyPassword_->setEchoMode(QLineEdit::Password);
    proxyLayout->addRow(QStringLiteral("Username:"), proxyUser_);
    proxyLayout->addRow(QStringLiteral("Password:"), proxyPassword_);
    connectionLayout->addWidget(proxyBox);
    connectionLayout->addWidget(new QLabel(QStringLiteral(
        "VPN interface binding is configured by the operating system; this build uses QtNetwork's proxy engine."), connection));
    tabs->addTab(connection, QStringLiteral("Connection"));

    // Privacy
    auto* privacy = new QWidget(tabs);
    auto* privacyLayout = new QVBoxLayout(privacy);
    killSwitch_ = new QCheckBox(QStringLiteral("Kill switch - fail closed if proxy drops (recommended)"), privacy);
    allowLan_ = new QCheckBox(QStringLiteral("Allow LAN peers (only on a trusted network)"), privacy);
    encryption_ = new QCheckBox(QStringLiteral("Protocol encryption (MSE/PE) - obfuscation only"), privacy);
    privacyLayout->addWidget(killSwitch_);
    privacyLayout->addWidget(allowLan_);
    privacyLayout->addWidget(encryption_);
    privacyLayout->addWidget(new QLabel(QStringLiteral(
        "With a proxy enabled, DHT, PEX, LSD, UPnP, incoming connections and UDP trackers are disabled.\n"
        "Peers and proxy/VPN operators can still see the exit IP. See PRIVACY_LIMITS.md."), privacy));
    tabs->addTab(privacy, QStringLiteral("Privacy"));

    // Speed
    auto* speed = new QWidget(tabs);
    auto* speedLayout = new QFormLayout(speed);
    speedMode_ = new QComboBox(speed);
    speedMode_->addItems({QStringLiteral("Maximum privacy"), QStringLiteral("Balanced"),
                          QStringLiteral("Maximum speed (VPN bind required)")});
    speedLayout->addRow(QStringLiteral("Speed mode:"), speedMode_);
    downLimit_ = kibSpin(speed);
    upLimit_ = kibSpin(speed);
    speedLayout->addRow(QStringLiteral("Global download:"), downLimit_);
    speedLayout->addRow(QStringLiteral("Global upload:"), upLimit_);
    alternativeLimits_ = new QCheckBox(QStringLiteral("Use alternative limits"), speed);
    speedLayout->addRow(alternativeLimits_);
    altDown_ = kibSpin(speed);
    altUp_ = kibSpin(speed);
    speedLayout->addRow(QStringLiteral("Alternative down:"), altDown_);
    speedLayout->addRow(QStringLiteral("Alternative up:"), altUp_);
    tabs->addTab(speed, QStringLiteral("Speed"));

    // Folders
    auto* folders = new QWidget(tabs);
    auto* folderLayout = new QFormLayout(folders);
    torrentFolder_ = new QCheckBox(
        QStringLiteral("Put files in a folder named after the torrent"), folders);
    folderLayout->addRow(torrentFolder_);
    incomplete_ = folderEdit(folders);
    moveCompleted_ = folderEdit(folders);
    folderLayout->addRow(QStringLiteral("Incomplete:"), folderRow(incomplete_, folders,
                                                                  QStringLiteral("Incomplete folder")));
    folderLayout->addRow(QStringLiteral("Move completed:"), folderRow(moveCompleted_, folders,
                                                                      QStringLiteral("Completed folder")));
    watchList_ = new QListWidget(folders);
    auto* watchButtons = new QHBoxLayout;
    auto* addWatch = new QPushButton(QStringLiteral("Add folder..."), folders);
    auto* removeWatch = new QPushButton(QStringLiteral("Remove"), folders);
    watchButtons->addWidget(addWatch);
    watchButtons->addWidget(removeWatch);
    folderLayout->addRow(QStringLiteral("Watch folders:"), watchList_);
    folderLayout->addRow(QString(), watchButtons);
    tabs->addTab(folders, QStringLiteral("Folders"));

    // Behavior
    auto* behavior = new QWidget(tabs);
    auto* behaviorLayout = new QFormLayout(behavior);
    maxActive_ = new QSpinBox(behavior);
    maxActive_->setRange(0, 100);
    maxActive_->setValue(5);
    maxSeeds_ = new QSpinBox(behavior);
    maxSeeds_->setRange(0, 100);
    maxSeeds_->setValue(3);
    ratioLimit_ = new QSpinBox(behavior);
    ratioLimit_->setRange(0, 100);
    ratioLimit_->setValue(15);
    seedingAction_ = new QComboBox(behavior);
    seedingAction_->addItems({QStringLiteral("Pause"), QStringLiteral("Stop"),
                              QStringLiteral("Remove torrent"),
                              QStringLiteral("Remove torrent and data")});
    behaviorLayout->addRow(QStringLiteral("Max active downloads:"), maxActive_);
    behaviorLayout->addRow(QStringLiteral("Max active seeds:"), maxSeeds_);
    behaviorLayout->addRow(QStringLiteral("Seed until ratio (x10):"), ratioLimit_);
    behaviorLayout->addRow(QStringLiteral("Action when reached:"), seedingAction_);
    tabs->addTab(behavior, QStringLiteral("Behavior"));

    // Appearance
    auto* appearance = new QWidget(tabs);
    auto* appearanceLayout = new QVBoxLayout(appearance);
    darkTheme_ = new QCheckBox(QStringLiteral("Dark theme (uncheck for light mode)"), appearance);
    appearanceLayout->addWidget(darkTheme_);
    tabs->addTab(appearance, QStringLiteral("Appearance"));

    outer->addWidget(tabs);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    outer->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::apply);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(addWatch, &QPushButton::clicked, this, &SettingsDialog::addWatchFolder);
    connect(removeWatch, &QPushButton::clicked, this, &SettingsDialog::removeWatchFolder);
}

void SettingsDialog::load(bool proxyEnabled, const QString& proxyHost, int proxyPort,
                          const QString& proxyUser, const QString& proxyPassword,
                          bool killSwitch, bool encryption, int speedMode,
                          int downKib, int upKib, const QString& incomplete,
                          const QString& moveCompleted, const QStringList& watchFolders,
                          bool darkTheme, bool torrentFolder, bool allowLan) {
    proxyEnabled_->setChecked(proxyEnabled);
    proxyHost_->setText(proxyHost);
    proxyPort_->setValue(proxyPort);
    proxyUser_->setText(proxyUser);
    proxyPassword_->setText(proxyPassword);
    killSwitch_->setChecked(killSwitch);
    allowLan_->setChecked(allowLan);
    encryption_->setChecked(encryption);
    speedMode_->setCurrentIndex(qBound(0, speedMode, 2));
    downLimit_->setValue(downKib);
    upLimit_->setValue(upKib);
    incomplete_->setText(incomplete);
    moveCompleted_->setText(moveCompleted);
    torrentFolder_->setChecked(torrentFolder);
    watchList_->clear();
    watchList_->addItems(watchFolders);
    darkTheme_->setChecked(darkTheme);
}

void SettingsDialog::addWatchFolder() {
    const QString path = QFileDialog::getExistingDirectory(this, QStringLiteral("Watch folder"),
        QString(), QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    if (!path.isEmpty() && watchList_->findItems(path, Qt::MatchExactly).isEmpty()) {
        watchList_->addItem(path);
    }
}

void SettingsDialog::removeWatchFolder() {
    for (auto* item : watchList_->selectedItems()) delete item;
}

void SettingsDialog::apply() {
    QStringList folders;
    for (int i = 0; i < watchList_->count(); ++i) folders.push_back(watchList_->item(i)->text());
    emit proxyChanged(proxyEnabled_->isChecked(), proxyHost_->text().trimmed(),
                      proxyPort_->value(), proxyUser_->text(), proxyPassword_->text());
    emit killSwitchChanged(killSwitch_->isChecked());
    emit allowLanChanged(allowLan_->isChecked());
    emit encryptionChanged(encryption_->isChecked());
    emit speedModeChanged(speedMode_->currentIndex());
    emit limitsChanged(downLimit_->value(), upLimit_->value());
    emit foldersChanged(incomplete_->text().trimmed(), moveCompleted_->text().trimmed());
    emit torrentFolderChanged(torrentFolder_->isChecked());
    emit watchFoldersChanged(folders);
    emit themeChanged(darkTheme_->isChecked());
    accept();
}
