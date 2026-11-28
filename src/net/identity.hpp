#pragma once

#include <QByteArray>

namespace tortor::net {

// 20 cryptographically random bytes with no fixed client prefix.
[[nodiscard]] QByteArray randomPeerId();

} // namespace tortor::net
