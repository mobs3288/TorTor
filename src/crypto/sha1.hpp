#pragma once

#include "common/result.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace tortor::crypto {

// Incremental SHA-1 (FIPS 180-4). Used for v1 info-hashes and piece verification.
class Sha1 {
public:
    Sha1() noexcept;

    void update(common::ByteSpan data) noexcept;
    void update(std::string_view text) noexcept;
    std::array<std::uint8_t, 20> finalize() noexcept;

    static std::array<std::uint8_t, 20> hash(common::ByteSpan data) noexcept;
    static std::array<std::uint8_t, 20> hash(std::string_view text) noexcept;

private:
    void transform(const std::uint8_t* block) noexcept;

    std::array<std::uint32_t, 5> state_{};
    std::array<std::uint8_t, 64> buffer_{};
    std::uint64_t fullBlockBits_{};
    std::size_t buffered_{};
};

} // namespace tortor::crypto
