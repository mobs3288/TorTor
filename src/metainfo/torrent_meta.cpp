#include "metainfo/torrent_meta.hpp"

#include "bencode/decode.hpp"
#include "bencode/encode.hpp"
#include "crypto/sha1.hpp"
#include "crypto/sha256.hpp"
#include "metainfo/path_sanitize.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

namespace tortor::metainfo {
namespace {

using common::ParseError;
using Code = ParseError::Code;

ParseError bad(Code code = Code::BadValue) {
    return ParseError{code, 0};
}

std::string bytesToString(const std::uint8_t* data, std::size_t size) {
    return std::string(reinterpret_cast<const char*>(data), size);
}

template <std::size_t N>
std::string arrayToString(const std::array<std::uint8_t, N>& bytes) {
    return bytesToString(bytes.data(), bytes.size());
}

bool isString(const bencode::Value* value) noexcept {
    return value != nullptr && value->kind == bencode::Value::Kind::String;
}

bool isInteger(const bencode::Value* value) noexcept {
    return value != nullptr && value->kind == bencode::Value::Kind::Integer;
}

bool isList(const bencode::Value* value) noexcept {
    return value != nullptr && value->kind == bencode::Value::Kind::List;
}

bool isDict(const bencode::Value* value) noexcept {
    return value != nullptr && value->kind == bencode::Value::Kind::Dict;
}

// Code::None means success; this avoids Result<void, E>.
ParseError addStringList(const bencode::Value* value,
                         std::vector<std::string>& out,
                         const common::Limits& limits) {
    if (value == nullptr) {
        return {};
    }
    if (isString(value)) {
        if (out.size() >= limits.maxTrackers) {
            return bad(Code::TooLarge);
        }
        out.push_back(value->str);
        return {};
    }
    if (isList(value)) {
        for (const auto& item : value->list) {
            if (!isString(&item)) {
                return bad();
            }
            if (out.size() >= limits.maxTrackers) {
                return bad(Code::TooLarge);
            }
            out.push_back(item.str);
        }
        return {};
    }
    return bad();
}

} // namespace

std::uint64_t TorrentMeta::totalLength() const noexcept {
    std::uint64_t sum = 0;
    for (const auto& file : files) {
        sum += file.length; // parse() already proved this cannot overflow
    }
    return sum;
}

common::Result<TorrentMeta, ParseError> parse(common::ByteSpan torrentBytes,
                                              const common::Limits& limits) {
    auto decoded = bencode::decode(torrentBytes, limits);
    if (!decoded.ok()) {
        return decoded.error();
    }
    if (!isDict(&decoded.value())) {
        return bad(Code::BadType);
    }
    const bencode::Value& top = decoded.value();

    TorrentMeta meta;

    if (const auto* announce = top.find("announce"); announce != nullptr) {
        const auto added = addStringList(announce, meta.trackers, limits);
        if (added.code != Code::None) {
            return added;
        }
    }
    if (const auto* tiers = top.find("announce-list"); tiers != nullptr) {
        if (!isList(tiers)) {
            return bad();
        }
        for (const auto& tier : tiers->list) {
            if (isList(&tier)) {
                for (const auto& url : tier.list) {
                    if (!isString(&url)) {
                        return bad();
                    }
                    if (meta.trackers.size() >= limits.maxTrackers) {
                        return bad(Code::TooLarge);
                    }
                    meta.trackers.push_back(url.str);
                }
            } else if (isString(&tier)) {
                if (meta.trackers.size() >= limits.maxTrackers) {
                    return bad(Code::TooLarge);
                }
                meta.trackers.push_back(tier.str);
            } else {
                return bad();
            }
        }
    }

    if (const auto* urlList = top.find("url-list"); urlList != nullptr) {
        std::vector<std::string> seeds;
        const auto added = addStringList(urlList, seeds, limits);
        if (added.code != Code::None) {
            return added;
        }
        for (auto& seed : seeds) {
            meta.urlSeeds.emplace_back(std::vector<std::string>{std::move(seed)});
        }
    }
    if (const auto* httpSeeds = top.find("httpseeds"); httpSeeds != nullptr) {
        if (isString(httpSeeds)) {
            std::string_view text = httpSeeds->str;
            while (!text.empty()) {
                const auto bar = text.find('|');
                const auto part = text.substr(0, bar);
                if (!part.empty()) {
                    meta.urlSeeds.emplace_back(std::vector<std::string>{std::string(part)});
                }
                text = bar == std::string_view::npos ? std::string_view{} : text.substr(bar + 1);
            }
        } else if (isList(httpSeeds)) {
            for (const auto& item : httpSeeds->list) {
                if (!isString(&item)) {
                    return bad();
                }
                meta.urlSeeds.emplace_back(std::vector<std::string>{item.str});
            }
        } else {
            return bad();
        }
    }

    const bencode::Value* info = top.find("info");
    if (!isDict(info)) {
        return bad(Code::BadType);
    }

    auto rawInfo = bencode::findTopLevelDictValue(torrentBytes, "info", limits);
    if (!rawInfo.ok()) {
        return rawInfo.error();
    }
    if (!rawInfo.value().has_value()) {
        return bad();
    }
    const common::ByteSpan infoBytes = *rawInfo.value();
    const auto sha1Digest = crypto::Sha1::hash(infoBytes);
    meta.infoHashV1 = arrayToString(sha1Digest);

    const bencode::Value* metaVersion = info->find("meta version");
    const bool isV2 = (isInteger(metaVersion) && metaVersion->integer == 2) ||
                      info->find("file tree") != nullptr;
    if (isV2) {
        const auto sha256Digest = crypto::Sha256::hash(infoBytes);
        meta.infoHashV2 = arrayToString(sha256Digest);
    }

    const bencode::Value* name = info->find("name");
    if (!isString(name)) {
        return bad();
    }
    auto safeName = sanitizeName(name->str, limits);
    if (!safeName.ok()) {
        return safeName.error();
    }
    meta.name = std::move(safeName.value());

    const bencode::Value* pieceLength = info->find("piece length");
    if (!isInteger(pieceLength) || pieceLength->integer <= 0 ||
        pieceLength->integer > (1 << 26)) {
        return bad();
    }
    meta.pieceLength = static_cast<std::uint64_t>(pieceLength->integer);

    const bencode::Value* pieces = info->find("pieces");
    if (!isString(pieces) || pieces->str.size() % 20 != 0 ||
        pieces->str.size() > limits.maxStrLen) {
        return bad();
    }
    const std::size_t pieceCount = pieces->str.size() / 20;
    if (pieceCount > limits.maxItems) {
        return bad(Code::TooLarge);
    }
    meta.pieceHashes.reserve(pieceCount);
    for (std::size_t i = 0; i < pieceCount; ++i) {
        meta.pieceHashes.push_back(pieces->str.substr(i * 20, 20));
    }

    const bencode::Value* singleLength = info->find("length");
    const bencode::Value* fileList = info->find("files");
    if ((singleLength != nullptr) == (fileList != nullptr)) {
        return bad();
    }

    if (singleLength != nullptr) {
        if (!isInteger(singleLength) || singleLength->integer < 0) {
            return bad();
        }
        FileEntry file;
        file.path.push_back(meta.name);
        file.length = static_cast<std::uint64_t>(singleLength->integer);
        meta.files.push_back(std::move(file));
    } else {
        if (!isList(fileList)) {
            return bad();
        }
        for (const auto& item : fileList->list) {
            if (!isDict(&item)) {
                return bad();
            }
            const bencode::Value* length = item.find("length");
            if (!isInteger(length) || length->integer < 0) {
                return bad();
            }
            const bencode::Value* path = item.find("path");
            if (!isList(path)) {
                return bad();
            }
            std::vector<std::string> rawPath;
            rawPath.reserve(path->list.size());
            for (const auto& part : path->list) {
                if (!isString(&part)) {
                    return bad();
                }
                rawPath.push_back(part.str);
            }
            auto safePath = sanitizePath(rawPath, limits);
            if (!safePath.ok()) {
                return safePath.error();
            }
            FileEntry file;
            file.path = std::move(safePath.value().components);
            file.length = static_cast<std::uint64_t>(length->integer);

            if (const auto* sha256 = item.find("sha256"); sha256 != nullptr) {
                if (!isString(sha256) || sha256->str.size() != 32) {
                    return bad();
                }
                file.sha256 = sha256->str;
            }
            meta.files.push_back(std::move(file));
        }
    }

    if (const auto* privateFlag = info->find("private"); privateFlag != nullptr) {
        if (!isInteger(privateFlag) ||
            (privateFlag->integer != 0 && privateFlag->integer != 1)) {
            return bad();
        }
        meta.privateTorrent = privateFlag->integer == 1;
    }

    constexpr std::uint64_t maxTotal = std::numeric_limits<std::uint64_t>::max();
    std::uint64_t runningTotal = 0;
    for (const auto& file : meta.files) {
        if (file.length > maxTotal - runningTotal) {
            return bad(Code::Overflow);
        }
        runningTotal += file.length;
    }

    if (!isV2) {
        const std::uint64_t total = meta.totalLength();
        const std::uint64_t expected = total / meta.pieceLength +
                                       ((total % meta.pieceLength == 0) ? 0u : 1u);
        if (meta.pieceHashes.size() != expected) {
            return bad();
        }
    }

    return meta;
}

} // namespace tortor::metainfo
