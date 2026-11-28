#include "crypto/sha1.hpp"

namespace tortor::crypto {
namespace {

constexpr std::uint32_t rotl(std::uint32_t value, unsigned count) noexcept {
    return (value << count) | (value >> (32u - count));
}

} // namespace

Sha1::Sha1() noexcept
    : state_{0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u} {}

void Sha1::transform(const std::uint8_t* block) noexcept {
    std::array<std::uint32_t, 80> words{};
    for (std::size_t i = 0; i < 16; ++i) {
        words[i] = (static_cast<std::uint32_t>(block[4 * i]) << 24) |
                   (static_cast<std::uint32_t>(block[4 * i + 1]) << 16) |
                   (static_cast<std::uint32_t>(block[4 * i + 2]) << 8) |
                   static_cast<std::uint32_t>(block[4 * i + 3]);
    }
    for (std::size_t i = 16; i < 80; ++i) {
        words[i] = rotl(words[i - 3] ^ words[i - 8] ^ words[i - 14] ^ words[i - 16], 1);
    }

    std::uint32_t a = state_[0];
    std::uint32_t b = state_[1];
    std::uint32_t c = state_[2];
    std::uint32_t d = state_[3];
    std::uint32_t e = state_[4];

    for (std::size_t i = 0; i < 80; ++i) {
        std::uint32_t f{};
        std::uint32_t k{};
        if (i < 20) {
            f = (b & c) | ((~b) & d);
            k = 0x5A827999u;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1u;
        } else if (i < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8F1BBCDCu;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6u;
        }
        const std::uint32_t temp = rotl(a, 5) + f + e + k + words[i];
        e = d;
        d = c;
        c = rotl(b, 30);
        b = a;
        a = temp;
    }

    state_[0] += a;
    state_[1] += b;
    state_[2] += c;
    state_[3] += d;
    state_[4] += e;
}

void Sha1::update(common::ByteSpan data) noexcept {
    for (const std::uint8_t byte : data) {
        buffer_[buffered_++] = byte;
        if (buffered_ == buffer_.size()) {
            transform(buffer_.data());
            fullBlockBits_ += 512;
            buffered_ = 0;
        }
    }
}

void Sha1::update(std::string_view text) noexcept {
    update(common::asBytes(text));
}

std::array<std::uint8_t, 20> Sha1::finalize() noexcept {
    const std::uint64_t totalBits = fullBlockBits_ + static_cast<std::uint64_t>(buffered_) * 8u;
    buffer_[buffered_++] = 0x80;
    if (buffered_ > 56) {
        while (buffered_ < buffer_.size()) {
            buffer_[buffered_++] = 0;
        }
        transform(buffer_.data());
        buffered_ = 0;
    }
    while (buffered_ < 56) {
        buffer_[buffered_++] = 0;
    }
    for (int i = 7; i >= 0; --i) {
        buffer_[buffered_++] = static_cast<std::uint8_t>(totalBits >> (8 * i));
    }
    transform(buffer_.data());

    std::array<std::uint8_t, 20> digest{};
    for (std::size_t i = 0; i < state_.size(); ++i) {
        for (std::size_t j = 0; j < 4; ++j) {
            digest[4 * i + j] = static_cast<std::uint8_t>(state_[i] >> (8 * (3 - j)));
        }
    }
    return digest;
}

std::array<std::uint8_t, 20> Sha1::hash(common::ByteSpan data) noexcept {
    Sha1 sha;
    sha.update(data);
    return sha.finalize();
}

std::array<std::uint8_t, 20> Sha1::hash(std::string_view text) noexcept {
    return hash(common::asBytes(text));
}

} // namespace tortor::crypto
