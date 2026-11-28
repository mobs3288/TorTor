#include "storage/safe_file.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace tortor::storage {
namespace {

#ifdef Q_OS_WIN

QString finalPath(HANDLE handle) {
    wchar_t buffer[32768]{};
    const DWORD length = GetFinalPathNameByHandleW(handle, buffer, 32768, FILE_NAME_NORMALIZED);
    if (length == 0 || length >= 32768) return {};
    QString result = QString::fromWCharArray(buffer, static_cast<int>(length));
    if (result.startsWith(QStringLiteral("\\\\?\\"))) result.remove(0, 4);
    return QDir::toNativeSeparators(result);
}

bool underRoot(const QString& canonicalRoot, const QString& candidate) {
    QString root = canonicalRoot.toLower();
    QString path = candidate.toLower();
    if (!root.endsWith(QLatin1Char('\\'))) root += QLatin1Char('\\');
    return path.startsWith(root, Qt::CaseInsensitive);
}

QString canonicalRootPath(const QString& root) {
    HANDLE dir = CreateFileW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(root).utf16()),
                             FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr, OPEN_EXISTING,
                             FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
                             nullptr);
    if (dir == INVALID_HANDLE_VALUE) return {};
    const QString result = finalPath(dir);
    CloseHandle(dir);
    return result;
}

// Opens the file without following reparse points and verifies containment via
// the handle's final path. `deleteOnClose` is used for the removal path.
HANDLE openConfined(const QString& root, const QString& absolutePath,
                    DWORD extraFlags, QString* error) {
    const QString canonicalRoot = canonicalRootPath(root);
    if (canonicalRoot.isEmpty()) {
        if (error) *error = QStringLiteral("Cannot resolve save root");
        return INVALID_HANDLE_VALUE;
    }
    const QString path = QDir::toNativeSeparators(absolutePath);
    HANDLE handle = CreateFileW(reinterpret_cast<const wchar_t*>(path.utf16()),
                                GENERIC_READ | GENERIC_WRITE | DELETE,
                                FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                                FILE_FLAG_OPEN_REPARSE_POINT | extraFlags, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        if (error) *error = QStringLiteral("Cannot open file");
        return INVALID_HANDLE_VALUE;
    }

    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(handle, &info) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        CloseHandle(handle);
        if (error) *error = QStringLiteral("Refusing reparse point or directory");
        return INVALID_HANDLE_VALUE;
    }

    const QString resolved = finalPath(handle);
    if (resolved.isEmpty() || !underRoot(canonicalRoot, resolved)) {
        CloseHandle(handle);
        if (error) *error = QStringLiteral("File escapes the save folder");
        return INVALID_HANDLE_VALUE;
    }
    return handle;
}

#endif

bool confinedFallbackRoot(const QString& root, const QString& absolutePath, QString* error) {
    const QString canonicalRoot = QFileInfo(root).canonicalFilePath();
    const QString canonicalFile = QFileInfo(absolutePath).canonicalFilePath();
    if (canonicalRoot.isEmpty() || canonicalFile.isEmpty() ||
        !canonicalFile.startsWith(canonicalRoot, Qt::CaseInsensitive)) {
        if (error) *error = QStringLiteral("File escapes the save folder");
        return false;
    }
    return true;
}

} // namespace

bool preallocateConfined(const QString& root, const QString& absolutePath,
                         qint64 length, QString* error) {
#ifdef Q_OS_WIN
    HANDLE handle = openConfined(root, absolutePath, FILE_ATTRIBUTE_NORMAL, error);
    if (handle == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER distance{};
    distance.QuadPart = length;
    const bool ok = SetFilePointerEx(handle, distance, nullptr, FILE_BEGIN) &&
                    SetEndOfFile(handle);
    if (!ok && error) *error = QStringLiteral("Cannot set file length");
    CloseHandle(handle);
    return ok;
#else
    if (!confinedFallbackRoot(root, absolutePath, error)) return false;
    QFile file(absolutePath);
    if (!file.open(QIODevice::ReadWrite) || !file.resize(length)) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
#endif
}

bool writeConfined(const QString& root, const QString& absolutePath,
                   qint64 offset, const QByteArray& data, QString* error) {
#ifdef Q_OS_WIN
    HANDLE handle = openConfined(root, absolutePath, FILE_ATTRIBUTE_NORMAL, error);
    if (handle == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER distance{};
    distance.QuadPart = offset;
    bool ok = SetFilePointerEx(handle, distance, nullptr, FILE_BEGIN);
    DWORD written = 0;
    if (ok) ok = WriteFile(handle, data.constData(), static_cast<DWORD>(data.size()), &written, nullptr) &&
                 written == static_cast<DWORD>(data.size());
    if (!ok && error) *error = QStringLiteral("Confined write failed");
    CloseHandle(handle);
    return ok;
#else
    if (!confinedFallbackRoot(root, absolutePath, error)) return false;
    QFile file(absolutePath);
    if (!file.open(QIODevice::ReadWrite) || !file.seek(offset) ||
        file.write(data) != data.size()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
#endif
}

bool readConfined(const QString& root, const QString& absolutePath,
                  qint64 offset, qint64 length, QByteArray* out, QString* error) {
    if (!out || length < 0) return false;
    out->clear();
#ifdef Q_OS_WIN
    HANDLE handle = openConfined(root, absolutePath, FILE_ATTRIBUTE_NORMAL, error);
    if (handle == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER distance{};
    distance.QuadPart = offset;
    bool ok = SetFilePointerEx(handle, distance, nullptr, FILE_BEGIN);
    QByteArray buffer;
    buffer.resize(static_cast<int>(length));
    DWORD read = 0;
    if (ok && length > 0) {
        ok = ReadFile(handle, buffer.data(), static_cast<DWORD>(length), &read, nullptr);
        buffer.resize(static_cast<int>(read));
    }
    if (ok) *out = buffer;
    if (!ok && error) *error = QStringLiteral("Confined read failed");
    CloseHandle(handle);
    return ok;
#else
    if (!confinedFallbackRoot(root, absolutePath, error)) return false;
    QFile file(absolutePath);
    if (!file.open(QIODevice::ReadOnly) || !file.seek(offset)) {
        if (error) *error = file.errorString();
        return false;
    }
    *out = file.read(length);
    return true;
#endif
}

bool removeConfined(const QString& root, const QString& absolutePath, QString* error) {
#ifdef Q_OS_WIN
    HANDLE handle = openConfined(root, absolutePath, FILE_FLAG_DELETE_ON_CLOSE, error);
    if (handle == INVALID_HANDLE_VALUE) return false;
    CloseHandle(handle); // deletes the verified file
    return true;
#else
    if (!confinedFallbackRoot(root, absolutePath, error)) return false;
    return QFile::remove(absolutePath);
#endif
}

} // namespace tortor::storage
