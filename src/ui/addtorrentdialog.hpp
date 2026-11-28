#pragma once

#include <QDialog>
#include <QMap>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QRadioButton;
class QTreeWidget;

class AddTorrentDialog : public QDialog {
    Q_OBJECT
public:
    explicit AddTorrentDialog(QWidget* parent = nullptr);

    void setTorrentFile(const QString& path);
    void setMagnet(const QString& magnet);
    void setDefaultFolder(const QString& folder);
    void setCategoryDefaults(const QMap<QString, QString>& defaults);

signals:
    void setCategoryDefault(const QString& category, const QString& folder);

    void addData(const QByteArray& data, const QString& savePath,
                 const QString& category, bool startPaused);
    void addMagnet(const QString& magnet, const QString& savePath,
                   const QString& category, bool startPaused);

private slots:
    void browseFile();
    void browseFolder();
    void updateMode();
    void acceptDialog();

private:
    void refreshFiles();
    void updateFolderInfo();

    QRadioButton* fileRadio_{nullptr};
    QRadioButton* magnetRadio_{nullptr};
    QLineEdit* fileEdit_{nullptr};
    QLineEdit* magnetEdit_{nullptr};
    QLineEdit* folderEdit_{nullptr};
    QComboBox* category_{nullptr};
    QCheckBox* paused_{nullptr};
    QCheckBox* defaultForCategory_{nullptr};
    QTreeWidget* files_{nullptr};
    QLabel* folderInfo_{nullptr};
    QByteArray currentData_;
    QMap<QString, QString> categoryDefaults_;
};
