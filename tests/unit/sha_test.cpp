#include "support/test_framework.hpp"

#include "common/hex.hpp"
#include "crypto/sha1.hpp"
#include "crypto/sha256.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace {

std::string hex1(const std::array<std::uint8_t, 20>& bytes) {
    return tortor::common::toHex(bytes);
}

std::string hex256(const std::array<std::uint8_t, 32>& bytes) {
    return tortor::common::toHex(bytes);
}

} // namespace

TEST(SHA, KnownVectors) {
    EXPECT_EQ(hex1(tortor::crypto::Sha1::hash("")),
              std::string("da39a3ee5e6b4b0d3255bfef95601890afd80709"));
    EXPECT_EQ(hex1(tortor::crypto::Sha1::hash("abc")),
              std::string("a9993e364706816aba3e25717850c26c9cd0d89d"));
    EXPECT_EQ(hex1(tortor::crypto::Sha1::hash(
                  "The quick brown fox jumps over the lazy dog")),
              std::string("2fd4e1c67a2d28fced849ee1bb76e7391b93eb12"));

    EXPECT_EQ(hex256(tortor::crypto::Sha256::hash("")),
              std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    EXPECT_EQ(hex256(tortor::crypto::Sha256::hash("abc")),
              std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
}

TEST(SHA, IncrementalMatchesOneShot) {
    const std::string message(100000, 'x');

    tortor::crypto::Sha1 incrementalSha1;
    tortor::crypto::Sha256 incrementalSha256;
    for (std::size_t offset = 0; offset < message.size(); offset += 137) {
        const std::size_t length = std::min<std::size_t>(137, message.size() - offset);
        incrementalSha1.update(std::string_view(message).substr(offset, length));
        incrementalSha256.update(std::string_view(message).substr(offset, length));
    }

    EXPECT_EQ(hex1(incrementalSha1.finalize()),
              hex1(tortor::crypto::Sha1::hash(message)));
    EXPECT_EQ(hex256(incrementalSha256.finalize()),
              hex256(tortor::crypto::Sha256::hash(message)));
}

TEST(SHA, HexRoundTrip) {
    const auto digest = tortor::crypto::Sha1::hash("abc");
    const std::string text = tortor::common::toHex(digest);
    std::string decoded;
    EXPECT_TRUE(tortor::common::fromHex(text, decoded));
    EXPECT_EQ(decoded, std::string(reinterpret_cast<const char*>(digest.data()), digest.size()));
    EXPECT_FALSE(tortor::common::fromHex("abc", decoded));
    EXPECT_FALSE(tortor::common::fromHex("zz", decoded));
}
