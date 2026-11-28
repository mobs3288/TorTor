#include "crypto/win_secret.hpp"

#include <QByteArray>

#ifdef Q_OS_WIN
#include <windows.h>
#include <wincrypt.h>
#endif

namespace tortor::crypto {
namespace {

constexpr char kDpapiPrefix[] = "dpapi1:";
constexpr char kPlainPrefix[] = "plain1:";

} // namespace

QString protectSecret(const QByteArray& plaintext) {
#ifdef Q_OS_WIN
    DATA_BLOB in{};
    in.cbData = static_cast<DWORD>(plaintext.size());
    in.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(plaintext.constData()));
    DATA_BLOB out{};
    if (CryptProtectData(&in, L"TorTor proxy credential", nullptr, nullptr, nullptr,
                         CRYPTPROTECT_UI_FORBIDDEN, &out)) {
        const QByteArray protectedBytes(reinterpret_cast<const char*>(out.pbData),
                                        static_cast<int>(out.cbData));
        LocalFree(out.pbData);
        return QString::fromLatin1(kDpapiPrefix) +
               QString::fromLatin1(protectedBytes.toBase64());
    }
#endif
    return QString::fromLatin1(kPlainPrefix) +
           QString::fromLatin1(plaintext.toBase64());
}

QByteArray unprotectSecret(const QString& stored) {
    const QByteArray raw = stored.toUtf8();
    if (raw.startsWith(kDpapiPrefix)) {
#ifdef Q_OS_WIN
        const QByteArray blob = QByteArray::fromBase64(raw.mid(7));
        DATA_BLOB in{};
        in.cbData = static_cast<DWORD>(blob.size());
        in.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(blob.constData()));
        DATA_BLOB out{};
        if (CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr,
                               CRYPTPROTECT_UI_FORBIDDEN, &out)) {
            const QByteArray result(reinterpret_cast<const char*>(out.pbData),
                                    static_cast<int>(out.cbData));
            LocalFree(out.pbData);
            return result;
        }
#endif
        return {}; // protected value cannot be read on this platform/account
    }
    if (raw.startsWith(kPlainPrefix)) {
        return QByteArray::fromBase64(raw.mid(7));
    }
    return raw; // legacy plaintext migration
}

} // namespace tortor::crypto
