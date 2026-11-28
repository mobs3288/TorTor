#include "net/identity.hpp"

#include <QRandomGenerator>

namespace tortor::net {

QByteArray randomPeerId() {
    QByteArray id;
    id.reserve(20);
    for (int i = 0; i < 5; ++i) {
        const quint32 value = QRandomGenerator::global()->generate();
        for (int shift = 24; shift >= 0; shift -= 8) {
            id.append(static_cast<char>((value >> shift) & 0xff));
        }
    }
    return id;
}

} // namespace tortor::net
