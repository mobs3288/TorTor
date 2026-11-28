#pragma once

#include "common/result.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace tortor::metainfo {

struct FileEntry {
    std::vector<std::string> path; // sanitized components, relative to save root
    std::uint64_t length{};
    std::optional<std::string> sha256; // raw 32 bytes when present (v2 hybrid torrents)
};

struct TorrentMeta {
    std::string name;
    std::uint64_t pieceLength{};
    std::vector<std::string> pieceHashes; // raw 20-byte SHA-1 digests
    std::vector<FileEntry> files;
    std::vector<std::string> trackers;
    std::vector<std::vector<std::string>> urlSeeds;
    std::optional<std::string> infoHashV1; // raw 20 bytes
    std::optional<std::string> infoHashV2; // raw 32 bytes
    bool privateTorrent{};

    [[nodiscard]] std::uint64_t totalLength() const noexcept;
};

// Parses and validates a complete .torrent file. The info-hash is computed
// over the exact raw info-dict bytes, never over a re-encoding.
[[nodiscard]] common::Result<TorrentMeta, common::ParseError>
parse(common::ByteSpan torrentBytes, const common::Limits& limits);

} // namespace tortor::metainfo
