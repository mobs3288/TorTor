#include "ui/addtorrentdialog.hpp"

#include "bencode/decode.hpp"
#include "common/result.hpp"
#include "metainfo/torrent_meta.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QStorageInfo>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {
QString sizeText(qint64 bytes) {
    if (bytes < 1024) return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024LL * 1024) return QStringLiteral("%1 KiB").arg(bytes / 1024);
    if (bytes < 1024LL * 1024 * 1024)
        return QStringLiteral("%1 MiB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
    return QStringLiteral("%1 GiB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}
} // namespace

AddTorrentDialog::AddTorrentDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("Add torrent"));
    resize(680, 520);

    auto* layout = new QVBoxLayout(this);
    auto* source = new QGroupBox(QStringLiteral("Source"), this);
    auto* sourceLayout = new QVBoxLayout(source);
    fileRadio_ = new QRadioButton(QStringLiteral("Torrent file"), source);
    magnetRadio_ = new QRadioButton(QStringLiteral("Magnet link"), source);
    fileRadio_->setChecked(true);

    auto* fileRow = new QHBoxLayout;
    fileEdit_ = new QLineEdit(source);
    fileEdit_->setPlaceholderText(QStringLiteral("Path to .torrent file"));
    auto* fileButton = new QPushButton(QStringLiteral("Browse..."), source);
    fileRow->addWidget(fileEdit_);
    fileRow->addWidget(fileButton);

    magnetEdit_ = new QLineEdit(source);
    magnetEdit_->setPlaceholderText(QStringLiteral("magnet:?xt=urn:btih:..."));

    sourceLayout->addWidget(fileRadio_);
    sourceLayout->addLayout(fileRow);
    sourceLayout->addWidget(magnetRadio_);
    sourceLayout->addWidget(magnetEdit_);
    layout->addWidget(source);

    auto* folderBox = new QGroupBox(QStringLiteral("Save location"), this);
    auto* folderLayout = new QFormLayout(folderBox);
    folderEdit_ = new QLineEdit(folderBox);
    auto* folderRow = new QHBoxLayout;
    folderRow->addWidget(folderEdit_);
    auto* browse = new QPushButton(QStringLiteral("Browse..."), folderBox);
    folderRow->addWidget(browse);
    folderLayout->addRow(QStringLiteral("Save to:"), folderRow);
    category_ = new QComboBox(folderBox);
    category_->addItems({QStringLiteral("Uncategorized"), QStringLiteral("Linux"),
                         QStringLiteral("Documents"), QStringLiteral("Video"),
                         QStringLiteral("Other")});
    folderLayout->addRow(QStringLiteral("Category:"), category_);
    paused_ = new QCheckBox(QStringLiteral("Start paused"), folderBox);
    folderLayout->addRow(QString(), paused_);
    defaultForCategory_ = new QCheckBox(
        QStringLiteral("Set as default for this category"), folderBox);
    folderLayout->addRow(QString(), defaultForCategory_);
    folderInfo_ = new QLabel(folderBox);
    folderInfo_->setWordWrap(true);
    folderLayout->addRow(QString(), folderInfo_);
    layout->addWidget(folderBox);

    files_ = new QTreeWidget(this);
    files_->setHeaderLabels({QStringLiteral("File"), QStringLiteral("Size"), QStringLiteral("Priority")});
    files_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    layout->addWidget(files_);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    layout->addWidget(buttons);

    connect(fileButton, &QPushButton::clicked, this, &AddTorrentDialog::browseFile);
    connect(browse, &QPushButton::clicked, this, &AddTorrentDialog::browseFolder);
    connect(fileRadio_, &QRadioButton::toggled, this, &AddTorrentDialog::updateMode);
    connect(fileEdit_, &QLineEdit::textChanged, this, &AddTorrentDialog::refreshFiles);
    connect(folderEdit_, &QLineEdit::textChanged, this, &AddTorrentDialog::updateFolderInfo);
    connect(category_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
        const QString folder = categoryDefaults_.value(category_->currentText());
        if (!folder.isEmpty()) folderEdit_->setText(folder);
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &AddTorrentDialog::acceptDialog);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    updateMode();
}

void AddTorrentDialog::setTorrentFile(const QString& path) {
    fileRadio_->setChecked(true);
    fileEdit_->setText(path);
}

void AddTorrentDialog::setMagnet(const QString& magnet) {
    magnetRadio_->setChecked(true);
    magnetEdit_->setText(magnet);
}

void AddTorrentDialog::setDefaultFolder(const QString& folder) {
    const QString categoryDefault = categoryDefaults_.value(category_->currentText());
    folderEdit_->setText(categoryDefault.isEmpty() ? folder : categoryDefault);
    updateFolderInfo();
}

void AddTorrentDialog::setCategoryDefaults(const QMap<QString, QString>& defaults) {
    categoryDefaults_ = defaults;
    const QString folder = defaults.value(category_->currentText());
    if (!folder.isEmpty()) folderEdit_->setText(folder);
    updateFolderInfo();
}

void AddTorrentDialog::browseFile() {
    const QString path = QFileDialog::getOpenFileName(this,
        QStringLiteral("Select .torrent file"), QString(),
        QStringLiteral("Torrent files (*.torrent);;All files (*)"));
    if (!path.isEmpty()) fileEdit_->setText(path);
}

void AddTorrentDialog::browseFolder() {
    const QString path = QFileDialog::getExistingDirectory(this,
        QStringLiteral("Choose save folder"), folderEdit_->text(),
        QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    if (!path.isEmpty()) folderEdit_->setText(path);
}

void AddTorrentDialog::updateMode() {
    const bool fileMode = fileRadio_->isChecked();
    fileEdit_->setEnabled(fileMode);
    files_->setEnabled(fileMode);
    magnetEdit_->setEnabled(!fileMode);
    refreshFiles();
}

void AddTorrentDialog::refreshFiles() {
    files_->clear();
    currentData_.clear();
    if (!fileRadio_->isChecked()) return;
    QFile file(fileEdit_->text());
    if (!file.open(QIODevice::ReadOnly) || file.size() > 64 * 1024 * 1024) return;
    currentData_ = file.readAll();
    auto parsed = tortor::metainfo::parse(tortor::common::asBytes(currentData_),
                                          tortor::common::Limits{});
    if (!parsed.ok()) {
        files_->addTopLevelItem(new QTreeWidgetItem({QStringLiteral("Invalid torrent"), QString()}));
        return;
    }
    for (const auto& entry : parsed.value().files) {
        QString path;
        for (const auto& part : entry.path) {
            if (!path.isEmpty()) path += QLatin1Char('/');
            path += QString::fromStdString(part);
        }
        auto* item = new QTreeWidgetItem(files_);
        item->setText(0, path);
        item->setText(1, sizeText(static_cast<qint64>(entry.length)));
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(0, Qt::Checked);
    }
    files_->resizeColumnToContents(0);
}

void AddTorrentDialog::updateFolderInfo() {
    const QString path = folderEdit_->text();
    if (path.isEmpty()) {
        folderInfo_->setText(QStringLiteral("Choose a save folder."));
        return;
    }
    const QFileInfo info(path);
    if (!info.exists() || !info.isDir() || !info.isWritable()) {
        folderInfo_->setText(QStringLiteral("Warning: folder does not exist or is not writable."));
        return;
    }
    const QStorageInfo storage(path);
    folderInfo_->setText(QStringLiteral("Free space: %1").arg(sizeText(storage.bytesAvailable())));
}

void AddTorrentDialog::acceptDialog() {
    const QString folder = folderEdit_->text();
    const QFileInfo info(folder);
    if (!info.exists() || !info.isWritable()) {
        QMessageBox::warning(this, QStringLiteral("Invalid folder"),
                             QStringLiteral("The selected folder does not exist or is not writable."));
        return;
    }
    const QString category = category_->currentText();
    const bool paused = paused_->isChecked();
    if (defaultForCategory_->isChecked()) {
        emit setCategoryDefault(category, folder);
    }
    if (fileRadio_->isChecked()) {
        if (currentData_.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("No torrent"),
                                 QStringLiteral("Select a valid .torrent file."));
            return;
        }
        emit addData(currentData_, folder, category, paused);
    } else {
        const QString magnet = magnetEdit_->text().trimmed();
        if (!magnet.startsWith(QStringLiteral("magnet:"), Qt::CaseInsensitive)) {
            QMessageBox::warning(this, QStringLiteral("Invalid magnet"),
                                 QStringLiteral("Enter a magnet: URI."));
            return;
        }
        emit addMagnet(magnet, folder, category, paused);
    }
    accept();
}
