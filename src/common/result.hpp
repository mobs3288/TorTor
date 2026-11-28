#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <variant>

namespace tortor::common {

using ByteSpan = std::span<const std::uint8_t>;
using MutByteSpan = std::span<std::uint8_t>;

// Reinterpret an owned byte container as an immutable byte span.
inline ByteSpan asBytes(std::string_view text) noexcept {
    return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()};
}

struct ParseError {
    enum class Code {
        None,
        TooLarge,
        BadDepth,
        BadType,
        Overflow,
        Truncated,
        BadValue,
        DuplicateKey
    };

    Code code{Code::None};
    std::size_t offset{};
};

// Caps shared by every parser. Values are defensive, not protocol limits.
struct Limits {
    std::size_t maxBytes{64u * 1024u * 1024u};
    std::size_t maxDepth{32};
    std::size_t maxItems{1'000'000};
    std::size_t maxStrLen{16u * 1024u * 1024u};
    std::size_t maxPathComponents{64};
    std::size_t maxTrackers{2048};
};

// A minimal expected-like type. Parse failures are values, never exceptions.
template <class T, class E>
class [[nodiscard]] Result {
public:
    Result(T value) : storage_(std::move(value)) {}
    Result(E error) : storage_(std::move(error)) {}

    [[nodiscard]] bool ok() const noexcept { return std::holds_alternative<T>(storage_); }
    [[nodiscard]] explicit operator bool() const noexcept { return ok(); }

    T& value() { return std::get<T>(storage_); }
    const T& value() const { return std::get<T>(storage_); }
    E& error() { return std::get<E>(storage_); }
    const E& error() const { return std::get<E>(storage_); }

private:
    std::variant<T, E> storage_;
};

} // namespace tortor::common
