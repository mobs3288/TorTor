#pragma once

#include "engine/types.hpp"

#include <QAbstractTableModel>
#include <QStyledItemDelegate>
#include <QVector>

class TorrentModel : public QAbstractTableModel {
    Q_OBJECT
public:
    enum Column { Number, Name, Size, Done, Status, Down, Up, Peers, Eta, Ratio, Count };
    explicit TorrentModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;

    // uTorrent-style queue reordering: dragging a row changes its rank.
    bool moveRows(const QModelIndex& sourceParent, int sourceRow, int count,
                  const QModelIndex& destinationParent, int destinationRow) override;

    void setRows(const QVector<TorrentInfo>& rows);
    QString idAt(int row) const;
    TorrentInfo infoAt(int row) const;
    int rowForId(const QString& id) const;

private:
    QVector<TorrentInfo> rows_;
};

class ProgressDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;
};

