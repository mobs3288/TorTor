#pragma once

#include <QByteArray>
#include <QString>

namespace tortor::crypto {

// On Windows the value is protected with DPAPI (CryptProtectData). On other
// platforms it is base64-encoded and clearly marked as unprotected.
[[nodiscard]] QString protectSecret(const QByteArray& plaintext);

// Accepts values written by this helper and legacy plaintext values so that
// existing user settings keep working (migration compatibility).
[[nodiscard]] QByteArray unprotectSecret(const QString& stored);

} // namespace tortor::crypto
