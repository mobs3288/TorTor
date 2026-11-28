#include "common/hex.hpp"
#include "metainfo/torrent_meta.hpp"

#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: inspect_torrent <file.torrent>\n";
        return 2;
    }
    std::ifstream input(argv[1], std::ios::binary);
    if (!input) {
        std::cerr << "cannot open file\n";
        return 2;
    }
    const std::string bytes{std::istreambuf_iterator<char>{input},
                            std::istreambuf_iterator<char>{}};
    auto parsed = tortor::metainfo::parse(
        tortor::common::asBytes(bytes), tortor::common::Limits{});
    if (!parsed.ok()) {
        std::cerr << "parse failed: code=" << static_cast<int>(parsed.error().code)
                  << " offset=" << parsed.error().offset << '\n';
        return 1;
    }
    const auto& meta = parsed.value();
    std::cout << "name=" << meta.name << '\n';
    std::cout << "piece_length=" << meta.pieceLength << '\n';
    std::cout << "pieces=" << meta.pieceHashes.size() << '\n';
    std::cout << "files=" << meta.files.size() << '\n';
    std::cout << "total=" << meta.totalLength() << '\n';
    std::cout << "trackers=" << meta.trackers.size() << '\n';
    for (const auto& tracker : meta.trackers) std::cout << "  tracker=" << tracker << '\n';
    for (const auto& file : meta.files) {
        std::string path;
        for (const auto& part : file.path) {
            if (!path.empty()) path += '/';
            path += part;
        }
        std::cout << "  file=" << path << " size=" << file.length << '\n';
    }
    if (meta.infoHashV1) {
        std::array<std::uint8_t, 20> digest{};
        for (std::size_t i = 0; i < digest.size(); ++i) {
            digest[i] = static_cast<std::uint8_t>((*meta.infoHashV1)[i]);
        }
        std::cout << "infohash=" << tortor::common::toHex(digest) << '\n';
    }
    return 0;
}
