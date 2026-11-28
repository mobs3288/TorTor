#pragma once

#include <QDialog>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QListWidget;
class QSpinBox;

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget* parent = nullptr);

    void load(bool proxyEnabled, const QString& proxyHost, int proxyPort,
              const QString& proxyUser, const QString& proxyPassword,
              bool killSwitch, bool encryption, int speedMode,
              int downKib, int upKib, const QString& incomplete,
              const QString& moveCompleted, const QStringList& watchFolders,
              bool darkTheme, bool torrentFolder, bool allowLan);

signals:
    void proxyChanged(bool enabled, const QString& host, int port,
                      const QString& user, const QString& password);
    void killSwitchChanged(bool armed);
    void allowLanChanged(bool enabled);
    void encryptionChanged(bool enabled);
    void speedModeChanged(int mode);
    void limitsChanged(int downKib, int upKib);
    void foldersChanged(const QString& incomplete, const QString& moveCompleted);
    void torrentFolderChanged(bool enabled);
    void watchFoldersChanged(const QStringList& folders);
    void themeChanged(bool dark);

private slots:
    void apply();
    void addWatchFolder();
    void removeWatchFolder();

private:
    QCheckBox* proxyEnabled_{nullptr};
    QLineEdit* proxyHost_{nullptr};
    QSpinBox* proxyPort_{nullptr};
    QLineEdit* proxyUser_{nullptr};
    QLineEdit* proxyPassword_{nullptr};
    QCheckBox* killSwitch_{nullptr};
    QCheckBox* allowLan_{nullptr};
    QCheckBox* encryption_{nullptr};
    QComboBox* speedMode_{nullptr};
    QCheckBox* alternativeLimits_{nullptr};
    QSpinBox* downLimit_{nullptr};
    QSpinBox* upLimit_{nullptr};
    QSpinBox* altDown_{nullptr};
    QSpinBox* altUp_{nullptr};
    QLineEdit* incomplete_{nullptr};
    QLineEdit* moveCompleted_{nullptr};
    QCheckBox* torrentFolder_{nullptr};
    QListWidget* watchList_{nullptr};
    QSpinBox* maxActive_{nullptr};
    QSpinBox* maxSeeds_{nullptr};
    QSpinBox* ratioLimit_{nullptr};
    QComboBox* seedingAction_{nullptr};
    QCheckBox* darkTheme_{nullptr};
};
