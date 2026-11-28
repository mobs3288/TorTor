#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace tortor::common {

template <std::size_t N>
std::string toHex(const std::array<std::uint8_t, N>& bytes) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(N * 2);
    for (const auto byte : bytes) {
        out.push_back(digits[byte >> 4]);
        out.push_back(digits[byte & 0x0f]);
    }
    return out;
}

// Returns false for odd length or any non-hex character.
inline bool fromHex(std::string_view text, std::string& out) {
    if (text.size() % 2 != 0) {
        return false;
    }
    out.clear();
    out.reserve(text.size() / 2);
    auto nibble = [](char c, std::uint8_t& v) noexcept {
        if (c >= '0' && c <= '9') { v = static_cast<std::uint8_t>(c - '0'); return true; }
        if (c >= 'a' && c <= 'f') { v = static_cast<std::uint8_t>(c - 'a' + 10); return true; }
        if (c >= 'A' && c <= 'F') { v = static_cast<std::uint8_t>(c - 'A' + 10); return true; }
        return false;
    };
    for (std::size_t i = 0; i < text.size(); i += 2) {
        std::uint8_t hi{};
        std::uint8_t lo{};
        if (!nibble(text[i], hi) || !nibble(text[i + 1], lo)) {
            out.clear();
            return false;
        }
        out.push_back(static_cast<char>((hi << 4) | lo));
    }
    return true;
}

} // namespace tortor::common
