#include "ui/torrentmodel.hpp"

#include <QApplication>
#include <QColor>
#include <QFontMetrics>
#include <QPainter>
#include <QPalette>
#include <QStyle>

namespace {
QString formatSize(qint64 bytes) {
    if (bytes < 1024) return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024LL * 1024) return QStringLiteral("%1 KiB").arg(bytes / 1024);
    if (bytes < 1024LL * 1024 * 1024)
        return QStringLiteral("%1 MiB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
    return QStringLiteral("%1 GiB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

QString formatSpeed(double bytesPerSecond) {
    if (bytesPerSecond < 1) return QStringLiteral("0 B/s");
    if (bytesPerSecond < 1024) return QStringLiteral("%1 B/s").arg(static_cast<int>(bytesPerSecond));
    if (bytesPerSecond < 1024 * 1024)
        return QStringLiteral("%1 KiB/s").arg(bytesPerSecond / 1024.0, 0, 'f', 1);
    return QStringLiteral("%1 MiB/s").arg(bytesPerSecond / (1024.0 * 1024.0), 0, 'f', 2);
}

bool isErrorStatus(const QString& status) {
    return status == QStringLiteral("Error") ||
           status == QStringLiteral("Folder missing") ||
           status == QStringLiteral("Kill switch tripped") ||
           status.startsWith(QStringLiteral("Tracker error"));
}

// A stopped torrent is paused too, so "Paused" must not hide its real status.
QString statusLabel(const TorrentInfo& row) {
    if (isErrorStatus(row.status)) return row.status;
    if (row.status == QStringLiteral("Stopped") || row.seedingStopped) {
        return QStringLiteral("Stopped");
    }
    if (row.paused) return QStringLiteral("Paused");
    return row.status;
}

// Mid-tone colors stay readable in both the light and dark themes.
QColor statusColor(const QString& label) {
    if (isErrorStatus(label)) return QColor(232, 96, 96);                 // error - red
    if (label == QStringLiteral("Stopped")) return QColor(155, 163, 175); // stopped - grey
    if (label == QStringLiteral("Paused")) return QColor(205, 170, 95);   // paused - amber
    if (label == QStringLiteral("Downloading") ||
        label == QStringLiteral("Fetching metadata")) {
        return QColor(95, 170, 235);                                     // active - blue
    }
    if (label == QStringLiteral("Seeding") || label == QStringLiteral("Done")) {
        return QColor(70, 195, 125);                                     // complete - green
    }
    if (label == QStringLiteral("Force started")) return QColor(110, 200, 225); // cyan
    if (label == QStringLiteral("Rechecking")) return QColor(230, 155, 80);     // orange
    return {};
}
} // namespace

TorrentModel::TorrentModel(QObject* parent) : QAbstractTableModel(parent) {}

int TorrentModel::rowCount(const QModelIndex&) const { return rows_.size(); }

int TorrentModel::columnCount(const QModelIndex&) const { return Count; }

QVariant TorrentModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= rows_.size()) return {};
    const auto& row = rows_[index.row()];
    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case Number: return index.row() + 1;
        case Name: return row.name;
        case Size: return formatSize(row.size);
        case Done: {
            // Never round 99.96% up to "100.0%" while bytes are still missing.
            const double percent = row.progress >= 0.999999
                ? 100.0 : qMin(99.9, row.progress * 100.0);
            return QStringLiteral("%1%").arg(percent, 0, 'f', 1);
        }
        case Status: return statusLabel(row);
        case Down: return formatSpeed(row.downSpeed);
        case Up: return formatSpeed(row.upSpeed);
        case Peers: return row.peers;
        case Eta: return row.eta < 0 ? QStringLiteral("-")
                                     : QStringLiteral("%1 s").arg(row.eta);
        case Ratio: return QStringLiteral("%1").arg(row.ratio, 0, 'f', 2);
        default: break;
        }
    }
    if (role == Qt::UserRole && index.column() == Done) return row.progress;
    if (role == Qt::TextAlignmentRole && index.column() != Name) return Qt::AlignRight;
    const QString label = statusLabel(row);
    if (role == Qt::ForegroundRole) {
        const QColor color = statusColor(label);
        if (color.isValid()) return color;
    }
    if (role == Qt::BackgroundRole && isErrorStatus(label)) {
        return QColor(232, 96, 96, 28);
    }
    return {};
}

QVariant TorrentModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
    static const QStringList headers{QStringLiteral("#"), QStringLiteral("Name"),
        QStringLiteral("Size"),
        QStringLiteral("Done"), QStringLiteral("Status"), QStringLiteral("Down"),
        QStringLiteral("Up"), QStringLiteral("Peers"), QStringLiteral("ETA"),
        QStringLiteral("Ratio")};
    return section < headers.size() ? headers[section] : QVariant{};
}

void TorrentModel::setRows(const QVector<TorrentInfo>& rows) {
    beginResetModel();
    rows_ = rows;
    endResetModel();
}

QString TorrentModel::idAt(int row) const {
    return row >= 0 && row < rows_.size() ? rows_[row].id : QString{};
}

TorrentInfo TorrentModel::infoAt(int row) const {
    return row >= 0 && row < rows_.size() ? rows_[row] : TorrentInfo{};
}

int TorrentModel::rowForId(const QString& id) const {
    for (int i = 0; i < rows_.size(); ++i) {
        if (rows_[i].id == id) return i;
    }
    return -1;
}

Qt::ItemFlags TorrentModel::flags(const QModelIndex& index) const {
    if (!index.isValid()) return Qt::NoItemFlags;
    return QAbstractTableModel::flags(index) | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled;
}

bool TorrentModel::moveRows(const QModelIndex&, int sourceRow, int count,
                            const QModelIndex&, int destinationRow) {
    if (sourceRow < 0 || count <= 0 || sourceRow + count > rows_.size()) return false;
    if (destinationRow < 0 || destinationRow > rows_.size()) return false;
    if (destinationRow >= sourceRow && destinationRow <= sourceRow + count) return false;

    const int insertionRow = destinationRow > sourceRow ? destinationRow - count : destinationRow;
    beginMoveRows(QModelIndex(), sourceRow, sourceRow + count - 1,
                  QModelIndex(), destinationRow);
    QVector<TorrentInfo> moved;
    moved.reserve(count);
    for (int i = 0; i < count; ++i) moved.push_back(rows_[sourceRow + i]);
    for (int i = 0; i < count; ++i) rows_.removeAt(sourceRow);
    for (int i = 0; i < count; ++i) rows_.insert(insertionRow + i, moved[i]);
    endMoveRows();
    return true;
}

void ProgressDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                             const QModelIndex& index) const {
    const bool ok = index.data(Qt::UserRole).canConvert<double>();
    if (!ok) { QStyledItemDelegate::paint(painter, option, index); return; }
    const double value = qBound(0.0, index.data(Qt::UserRole).toDouble(), 1.0);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);

    // Draw item background/selection first.
    QStyledItemDelegate::paint(painter, option, QModelIndex());

    const QRect bar = option.rect.adjusted(4, 5, -4, -5);
    painter->setBrush(option.palette.color(QPalette::Base).darker(115));
    painter->drawRoundedRect(bar, 3, 3);

    const int fillWidth = static_cast<int>(bar.width() * value);
    if (fillWidth > 0) {
        QRect filled = bar;
        filled.setWidth(fillWidth);
        painter->setBrush(QColor(value >= 0.9999 ? 45 : 70,
                                 value >= 0.9999 ? 150 : 140,
                                 value >= 0.9999 ? 80 : 190));
        painter->drawRoundedRect(filled, 3, 3);
    }

    painter->setPen(option.palette.color(
        option.state & QStyle::State_Selected ? QPalette::HighlightedText : QPalette::Text));
    painter->drawText(option.rect, Qt::AlignCenter, index.data(Qt::DisplayRole).toString());
    painter->restore();
}

