#include "net/policy.hpp"

#include <QHostAddress>
#include <QRegularExpression>
#include <QUrl>

namespace tortor::net {
namespace {

bool blocked(const QHostAddress& address) {
    if (address.isNull()) return true; // unspecified / null address

    // IPv4-mapped IPv6 must be evaluated as its IPv4 form.
    if (address.protocol() == QAbstractSocket::IPv6Protocol &&
        address.isInSubnet(QHostAddress(QStringLiteral("::ffff:0:0")), 96)) {
        const auto v4 = QHostAddress(address.toIPv4Address());
        return blocked(v4);
    }

    return address.isLoopback() || address.isPrivateUse() || address.isLinkLocal() ||
           address.isMulticast() || address.isBroadcast() ||
           address == QHostAddress(QHostAddress::Any) ||
           address == QHostAddress(QHostAddress::AnyIPv6);
}

} // namespace

bool isPublicAddress(const QString& literal) {
    if (literal == QStringLiteral("0.0.0.0") || literal == QStringLiteral("::")) {
        return false;
    }
    // Only IP literals are filtered here; hostnames are re-checked after DNS.
    static const QRegularExpression ipv4(QStringLiteral("^\\d{1,3}(\\.\\d{1,3}){3}$"));
    static const QRegularExpression ipv6(QStringLiteral("^[0-9a-fA-F:.]+$"));
    const bool isLiteral = ipv4.match(literal).hasMatch() || ipv6.match(literal).hasMatch();
    if (!isLiteral) return true;
    const QHostAddress address(literal);
    return !address.isNull() && !blocked(address);
}

bool isPublicResolvedAddress(const QString& literal) {
    const QHostAddress address(literal);
    if (address.isNull()) return false; // unresolved names are never "verified public"
    return !blocked(address);
}

bool isPublicEndpoint(const QString& hostOrLiteral) {
    return isPublicAddress(hostOrLiteral);
}

bool isAllowedTrackerUrl(const QUrl& url) {
    const QString scheme = url.scheme().toLower();
    if (scheme != QStringLiteral("http") && scheme != QStringLiteral("https") &&
        scheme != QStringLiteral("udp")) {
        return false;
    }
    if (url.host().isEmpty()) return false;
    return isPublicAddress(url.host());
}

} // namespace tortor::net
