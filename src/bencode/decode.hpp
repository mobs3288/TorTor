#pragma once

#include "bencode/value.hpp"

#include <optional>

namespace tortor::bencode {

// Decodes one complete bencoded value. Rejects trailing bytes, oversized data,
// excessive depth/item counts, non-canonical integers and unsorted dict keys.
[[nodiscard]] common::Result<Value, common::ParseError>
decode(common::ByteSpan data, const common::Limits& limits);

// Locates the exact raw byte span of a top-level dict value. This is required
// for info-hashes: hashing a re-encoded dict would change the hash for
// non-canonical (but common) torrent files.
[[nodiscard]] common::Result<std::optional<common::ByteSpan>, common::ParseError>
findTopLevelDictValue(common::ByteSpan data, std::string_view key, const common::Limits& limits);

} // namespace tortor::bencode
