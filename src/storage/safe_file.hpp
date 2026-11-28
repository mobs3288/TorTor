#pragma once

#include <QByteArray>
#include <QString>

namespace tortor::storage {

// All functions take an absolute target path plus the download root. On
// Windows they open with FILE_FLAG_OPEN_REPARSE_POINT, reject reparse points,
// and verify the handle's final path is under the root before touching data.
[[nodiscard]] bool preallocateConfined(const QString& root, const QString& absolutePath,
                                       qint64 length, QString* error);

[[nodiscard]] bool writeConfined(const QString& root, const QString& absolutePath,
                                 qint64 offset, const QByteArray& data, QString* error);

[[nodiscard]] bool readConfined(const QString& root, const QString& absolutePath,
                                qint64 offset, qint64 length, QByteArray* out,
                                QString* error);

[[nodiscard]] bool removeConfined(const QString& root, const QString& absolutePath,
                                  QString* error);

} // namespace tortor::storage
