#pragma once

#include <QString>

class QUrl;

namespace tortor::net {

// Returns false for IP literals that should never be contacted by default:
// loopback, private, link-local, multicast, unspecified, broadcast and
// IPv4-mapped IPv6 forms of those. Hostnames return true; they must be
// re-checked after DNS resolution (see isPublicResolvedAddress).
[[nodiscard]] bool isPublicAddress(const QString& literal);

// Convenience wrapper used for compact peer lists and tracker hosts.
[[nodiscard]] bool isPublicEndpoint(const QString& hostOrLiteral);

// Same check after DNS resolution, where we have a concrete QHostAddress.
[[nodiscard]] bool isPublicResolvedAddress(const QString& literal);

// Validates a tracker URL scheme and rejects literal private endpoints.
[[nodiscard]] bool isAllowedTrackerUrl(const QUrl& url);

} // namespace tortor::net
