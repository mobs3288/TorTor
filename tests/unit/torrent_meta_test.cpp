#include "support/test_framework.hpp"

#include "bencode/decode.hpp"
#include "bencode/encode.hpp"
#include "common/result.hpp"
#include "crypto/sha1.hpp"
#include "crypto/sha256.hpp"
#include "metainfo/torrent_meta.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace {

using tortor::bencode::Value;
using tortor::common::ByteSpan;
using tortor::common::Limits;
using tortor::common::ParseError;
using tortor::metainfo::TorrentMeta;

std::string piece(std::uint8_t fill) {
    return std::string(20, static_cast<char>(fill));
}

std::string arrayToString(const std::array<std::uint8_t, 20>& bytes) {
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

std::string arrayToString(const std::array<std::uint8_t, 32>& bytes) {
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

ByteSpan span(const std::string& text) {
    return tortor::common::asBytes(text);
}

Value singleFileInfo(std::uint64_t length = 32768, std::uint64_t pieceLength = 16384,
                     std::size_t pieceCount = 2) {
    Value info = Value::makeDict();
    info.dict.emplace_back("length", Value::makeInteger(static_cast<std::int64_t>(length)));
    info.dict.emplace_back("name", Value::makeString("ubuntu.iso"));
    info.dict.emplace_back("piece length", Value::makeInteger(static_cast<std::int64_t>(pieceLength)));
    std::string hashes;
    for (std::size_t i = 0; i < pieceCount; ++i) {
        hashes += piece(static_cast<std::uint8_t>(i + 1));
    }
    info.dict.emplace_back("pieces", Value::makeString(hashes));
    return info;
}

std::string makeTorrent(Value info) {
    Value top = Value::makeDict();
    top.dict.emplace_back("announce", Value::makeString("http://tracker.example/announce"));
    top.dict.emplace_back("info", std::move(info));
    return tortor::bencode::encode(top);
}

} // namespace

TEST(Metainfo, ParsesSingleFileTorrent) {
    const std::string bytes = makeTorrent(singleFileInfo());
    auto parsed = tortor::metainfo::parse(span(bytes), Limits{});
    EXPECT_TRUE(parsed.ok());
    if (!parsed.ok()) {
        return;
    }

    const TorrentMeta& meta = parsed.value();
    EXPECT_EQ(meta.name, std::string("ubuntu.iso"));
    EXPECT_EQ(meta.pieceLength, std::uint64_t{16384});
    EXPECT_EQ(meta.pieceHashes.size(), std::size_t{2});
    EXPECT_EQ(meta.files.size(), std::size_t{1});
    EXPECT_EQ(meta.files[0].path.size(), std::size_t{1});
    EXPECT_EQ(meta.files[0].path[0], std::string("ubuntu.iso"));
    EXPECT_EQ(meta.totalLength(), std::uint64_t{32768});
    EXPECT_EQ(meta.trackers.size(), std::size_t{1});
    EXPECT_FALSE(meta.privateTorrent);
}

TEST(Metainfo, InfoHashUsesRawInfoBytes) {
    const std::string bytes = makeTorrent(singleFileInfo());
    auto raw = tortor::bencode::findTopLevelDictValue(span(bytes), "info", Limits{});
    EXPECT_TRUE(raw.ok());
    auto parsed = tortor::metainfo::parse(span(bytes), Limits{});
    EXPECT_TRUE(parsed.ok());
    if (raw.ok() && raw.value().has_value() && parsed.ok()) {
        EXPECT_TRUE(parsed.value().infoHashV1.has_value());
        EXPECT_EQ(parsed.value().infoHashV1.value(),
                  arrayToString(tortor::crypto::Sha1::hash(*raw.value())));
        EXPECT_FALSE(parsed.value().infoHashV2.has_value());
    }
}

TEST(Metainfo, ParsesMultiFileTorrentWithTiers) {
    Value files = Value::makeList();

    Value first = Value::makeDict();
    first.dict.emplace_back("length", Value::makeInteger(1000));
    first.dict.emplace_back("path", tortor::bencode::Value::makeList());
    first.dict.back().second.list.emplace_back(Value::makeString("dir"));
    first.dict.back().second.list.emplace_back(Value::makeString("a.bin"));
    files.list.push_back(std::move(first));

    Value second = Value::makeDict();
    second.dict.emplace_back("length", Value::makeInteger(2000));
    second.dict.emplace_back("path", tortor::bencode::Value::makeList());
    second.dict.back().second.list.emplace_back(Value::makeString("b.bin"));
    files.list.push_back(std::move(second));

    Value info = Value::makeDict();
    info.dict.emplace_back("files", std::move(files));
    info.dict.emplace_back("name", Value::makeString("bundle"));
    info.dict.emplace_back("piece length", Value::makeInteger(1000));
    info.dict.emplace_back("pieces", Value::makeString(piece(1) + piece(2) + piece(3)));

    Value top = Value::makeDict();
    Value tiers = Value::makeList();
    Value tier = Value::makeList();
    tier.list.emplace_back(Value::makeString("udp://tracker.one:1337/announce"));
    tier.list.emplace_back(Value::makeString("https://tracker.two/announce"));
    tiers.list.push_back(std::move(tier));
    top.dict.emplace_back("announce-list", std::move(tiers));
    top.dict.emplace_back("info", std::move(info));
    const std::string bytes = tortor::bencode::encode(top);

    auto parsed = tortor::metainfo::parse(span(bytes), Limits{});
    EXPECT_TRUE(parsed.ok());
    if (!parsed.ok()) {
        return;
    }
    EXPECT_EQ(parsed.value().files.size(), std::size_t{2});
    EXPECT_EQ(parsed.value().files[0].path.size(), std::size_t{2});
    EXPECT_EQ(parsed.value().files[0].path[1], std::string("a.bin"));
    EXPECT_EQ(parsed.value().totalLength(), std::uint64_t{3000});
    EXPECT_EQ(parsed.value().pieceHashes.size(), std::size_t{3});
    EXPECT_EQ(parsed.value().trackers.size(), std::size_t{2});
    EXPECT_EQ(parsed.value().urlSeeds.size(), std::size_t{0});
}

TEST(Metainfo, ParsesWebSeedsAndPrivateFlag) {
    Value info = singleFileInfo();
    info.dict.emplace_back("private", Value::makeInteger(1));

    Value top = Value::makeDict();
    top.dict.emplace_back("info", std::move(info));
    top.dict.emplace_back("url-list", Value::makeString("https://mirror.example/ubuntu.iso"));
    const std::string bytes = tortor::bencode::encode(top);

    auto parsed = tortor::metainfo::parse(span(bytes), Limits{});
    EXPECT_TRUE(parsed.ok());
    if (parsed.ok()) {
        EXPECT_TRUE(parsed.value().privateTorrent);
        EXPECT_EQ(parsed.value().urlSeeds.size(), std::size_t{1});
        EXPECT_EQ(parsed.value().urlSeeds[0][0], std::string("https://mirror.example/ubuntu.iso"));
    }
}

TEST(Metainfo, ComputesV2InfoHashWhenMetaVersionIsTwo) {
    Value info = singleFileInfo();
    info.dict.emplace_back("meta version", Value::makeInteger(2));
    const std::string bytes = makeTorrent(std::move(info));

    auto raw = tortor::bencode::findTopLevelDictValue(span(bytes), "info", Limits{});
    auto parsed = tortor::metainfo::parse(span(bytes), Limits{});
    EXPECT_TRUE(parsed.ok());
    if (raw.ok() && raw.value().has_value() && parsed.ok()) {
        EXPECT_TRUE(parsed.value().infoHashV2.has_value());
        EXPECT_EQ(parsed.value().infoHashV2.value(),
                  arrayToString(tortor::crypto::Sha256::hash(*raw.value())));
    }
}

TEST(Metainfo, RejectsPathTraversalInFileList) {
    Value file = Value::makeDict();
    file.dict.emplace_back("length", Value::makeInteger(32768));
    Value path = Value::makeList();
    path.list.emplace_back(Value::makeString(".."));
    path.list.emplace_back(Value::makeString("evil.iso"));
    file.dict.emplace_back("path", std::move(path));

    Value files = Value::makeList();
    files.list.push_back(std::move(file));

    Value info = Value::makeDict();
    info.dict.emplace_back("files", std::move(files));
    info.dict.emplace_back("name", Value::makeString("bundle"));
    info.dict.emplace_back("piece length", Value::makeInteger(16384));
    info.dict.emplace_back("pieces", Value::makeString(piece(1) + piece(2)));

    auto parsed = tortor::metainfo::parse(span(makeTorrent(std::move(info))), Limits{});
    EXPECT_FALSE(parsed.ok());
}

TEST(Metainfo, RejectsPieceCountMismatch) {
    const auto bytes = makeTorrent(singleFileInfo(32768, 16384, 1));
    auto parsed = tortor::metainfo::parse(span(bytes), Limits{});
    EXPECT_FALSE(parsed.ok());
}

TEST(Metainfo, RejectsMissingInfoDict) {
    Value top = Value::makeDict();
    top.dict.emplace_back("announce", Value::makeString("http://tracker.example/announce"));
    auto parsed = tortor::metainfo::parse(span(tortor::bencode::encode(top)), Limits{});
    EXPECT_FALSE(parsed.ok());
}
