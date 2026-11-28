#include "bencode/decode.hpp"

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace tortor::bencode {
namespace {

constexpr bool isDigit(std::uint8_t byte) noexcept {
    return byte >= static_cast<std::uint8_t>('0') && byte <= static_cast<std::uint8_t>('9');
}

// Position of the first content byte of a length-prefixed string, given the
// position where its decimal length starts.
std::size_t stringContentStart(common::ByteSpan data, std::size_t begin) noexcept {
    std::size_t pos = begin;
    while (pos < data.size() && isDigit(data[pos])) {
        ++pos;
    }
    if (pos < data.size()) {
        ++pos; // ':'
    }
    return pos;
}

bool scanString(common::ByteSpan data, std::size_t& pos, const common::Limits& limits,
                std::size_t& length, common::ParseError& error) {
    error = {};
    if (pos >= data.size() || !isDigit(data[pos])) {
        error = {common::ParseError::Code::BadType, pos};
        return false;
    }

    std::uint64_t value = 0;
    std::size_t digits = 0;
    while (pos < data.size() && isDigit(data[pos])) {
        const auto digit = static_cast<std::uint64_t>(data[pos] - static_cast<std::uint8_t>('0'));
        if (value > (std::numeric_limits<std::uint64_t>::max() - digit) / 10u) {
            error = {common::ParseError::Code::Overflow, pos};
            return false;
        }
        value = value * 10u + digit;
        ++pos;
        ++digits;
    }
    if (digits > 1 && data[pos - digits] == static_cast<std::uint8_t>('0')) {
        error = {common::ParseError::Code::BadValue, pos - digits};
        return false;
    }
    if (pos >= data.size()) {
        error = {common::ParseError::Code::Truncated, pos};
        return false;
    }
    if (data[pos] != static_cast<std::uint8_t>(':')) {
        error = {common::ParseError::Code::BadValue, pos};
        return false;
    }
    ++pos;

    if (value > static_cast<std::uint64_t>(limits.maxStrLen)) {
        error = {common::ParseError::Code::TooLarge, pos};
        return false;
    }
    if (value > static_cast<std::uint64_t>(data.size() - pos)) {
        error = {common::ParseError::Code::Truncated, pos};
        return false;
    }
    length = static_cast<std::size_t>(value);
    pos += length;
    return true;
}

bool scanInteger(common::ByteSpan data, std::size_t& pos, std::int64_t& out,
                 common::ParseError& error) {
    error = {};
    if (pos >= data.size() || data[pos] != static_cast<std::uint8_t>('i')) {
        error = {common::ParseError::Code::BadType, pos};
        return false;
    }
    ++pos;
    bool negative = false;
    if (pos < data.size() && data[pos] == static_cast<std::uint8_t>('-')) {
        negative = true;
        ++pos;
    }
    if (pos >= data.size()) {
        error = {common::ParseError::Code::Truncated, pos};
        return false;
    }

    const std::size_t firstDigit = pos;
    std::uint64_t magnitude = 0;
    while (pos < data.size() && isDigit(data[pos])) {
        const auto digit = static_cast<std::uint64_t>(data[pos] - static_cast<std::uint8_t>('0'));
        if (magnitude > (std::numeric_limits<std::uint64_t>::max() - digit) / 10u) {
            error = {common::ParseError::Code::Overflow, pos};
            return false;
        }
        magnitude = magnitude * 10u + digit;
        ++pos;
    }
    if (pos == firstDigit) {
        error = {common::ParseError::Code::BadValue, pos};
        return false;
    }
    const std::size_t digitCount = pos - firstDigit;
    if (digitCount > 1 && data[firstDigit] == static_cast<std::uint8_t>('0')) {
        error = {common::ParseError::Code::BadValue, firstDigit};
        return false;
    }
    if (negative && digitCount == 1 && data[firstDigit] == static_cast<std::uint8_t>('0')) {
        error = {common::ParseError::Code::BadValue, firstDigit}; // -0 is not canonical
        return false;
    }
    if (pos >= data.size()) {
        error = {common::ParseError::Code::Truncated, pos};
        return false;
    }
    if (data[pos] != static_cast<std::uint8_t>('e')) {
        error = {common::ParseError::Code::BadValue, pos};
        return false;
    }
    ++pos;

    constexpr std::uint64_t minMagnitude = 1ull << 63;
    constexpr std::uint64_t maxMagnitude =
        static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    if (negative) {
        if (magnitude > minMagnitude) {
            error = {common::ParseError::Code::Overflow, firstDigit};
            return false;
        }
        out = (magnitude == minMagnitude)
                  ? std::numeric_limits<std::int64_t>::min()
                  : -static_cast<std::int64_t>(magnitude);
    } else {
        if (magnitude > maxMagnitude) {
            error = {common::ParseError::Code::Overflow, firstDigit};
            return false;
        }
        out = static_cast<std::int64_t>(magnitude);
    }
    return true;
}

bool skipValue(common::ByteSpan data, std::size_t& pos, std::size_t depth,
               const common::Limits& limits, std::size_t& items, common::ParseError& error) {
    if (depth > limits.maxDepth) {
        error = {common::ParseError::Code::BadDepth, pos};
        return false;
    }
    if (++items > limits.maxItems) {
        error = {common::ParseError::Code::TooLarge, pos};
        return false;
    }
    if (pos >= data.size()) {
        error = {common::ParseError::Code::Truncated, pos};
        return false;
    }

    const std::uint8_t first = data[pos];
    if (first == static_cast<std::uint8_t>('i')) {
        std::int64_t ignored{};
        return scanInteger(data, pos, ignored, error);
    }
    if (isDigit(first)) {
        std::size_t ignored{};
        return scanString(data, pos, limits, ignored, error);
    }
    if (first == static_cast<std::uint8_t>('l') || first == static_cast<std::uint8_t>('d')) {
        const bool isDict = first == static_cast<std::uint8_t>('d');
        ++pos;
        while (true) {
            if (pos >= data.size()) {
                error = {common::ParseError::Code::Truncated, pos};
                return false;
            }
            if (data[pos] == static_cast<std::uint8_t>('e')) {
                ++pos;
                return true;
            }
            if (isDict) {
                std::size_t ignored{};
                if (!scanString(data, pos, limits, ignored, error)) {
                    return false;
                }
            }
            if (!skipValue(data, pos, depth + 1, limits, items, error)) {
                return false;
            }
        }
    }
    error = {common::ParseError::Code::BadType, pos};
    return false;
}

struct Parser {
    common::ByteSpan data;
    std::size_t pos{};
    const common::Limits& limits;
    std::size_t items{};

    [[nodiscard]] common::ParseError error(common::ParseError::Code code) const {
        return {code, pos};
    }

    common::Result<Value, common::ParseError> parse(std::size_t depth) {
        if (depth > limits.maxDepth) {
            return error(common::ParseError::Code::BadDepth);
        }
        if (++items > limits.maxItems) {
            return error(common::ParseError::Code::TooLarge);
        }
        if (pos >= data.size()) {
            return error(common::ParseError::Code::Truncated);
        }

        const std::uint8_t first = data[pos];
        if (first == static_cast<std::uint8_t>('i')) {
            return parseInteger();
        }
        if (isDigit(first)) {
            return parseString();
        }
        if (first == static_cast<std::uint8_t>('l')) {
            return parseList(depth);
        }
        if (first == static_cast<std::uint8_t>('d')) {
            return parseDict(depth);
        }
        return error(common::ParseError::Code::BadType);
    }

    common::Result<Value, common::ParseError> parseInteger() {
        std::int64_t value{};
        common::ParseError parseError{};
        if (!scanInteger(data, pos, value, parseError)) {
            return parseError;
        }
        return Value::makeInteger(value);
    }

    common::Result<Value, common::ParseError> parseString() {
        const std::size_t begin = pos;
        std::size_t length{};
        common::ParseError parseError{};
        if (!scanString(data, pos, limits, length, parseError)) {
            return parseError;
        }
        const std::size_t content = stringContentStart(data, begin);
        return Value::makeString(std::string(
            reinterpret_cast<const char*>(data.data() + content), length));
    }

    common::Result<Value, common::ParseError> parseList(std::size_t depth) {
        ++pos; // 'l'
        Value result = Value::makeList();
        while (true) {
            if (pos >= data.size()) {
                return error(common::ParseError::Code::Truncated);
            }
            if (data[pos] == static_cast<std::uint8_t>('e')) {
                ++pos;
                return result;
            }
            auto item = parse(depth + 1);
            if (!item.ok()) {
                return item.error();
            }
            result.list.push_back(std::move(item.value()));
        }
    }

    common::Result<Value, common::ParseError> parseDict(std::size_t depth) {
        ++pos; // 'd'
        Value result = Value::makeDict();
        std::string previous;
        bool first = true;
        while (true) {
            if (pos >= data.size()) {
                return error(common::ParseError::Code::Truncated);
            }
            if (data[pos] == static_cast<std::uint8_t>('e')) {
                ++pos;
                return result;
            }
            auto keyResult = parseString();
            if (!keyResult.ok()) {
                return keyResult.error();
            }
            std::string key = std::move(keyResult.value().str);
            if (!first && key <= previous) {
                return error(key == previous ? common::ParseError::Code::DuplicateKey
                                             : common::ParseError::Code::BadValue);
            }
            previous = key;
            first = false;

            auto valueResult = parse(depth + 1);
            if (!valueResult.ok()) {
                return valueResult.error();
            }
            result.dict.emplace_back(std::move(key), std::move(valueResult.value()));
        }
    }
};

} // namespace

common::Result<Value, common::ParseError> decode(common::ByteSpan data,
                                                 const common::Limits& limits) {
    if (data.size() > limits.maxBytes) {
        return common::ParseError{common::ParseError::Code::TooLarge, 0};
    }
    Parser parser{data, 0, limits, 0};
    auto value = parser.parse(0);
    if (!value.ok()) {
        return value.error();
    }
    if (parser.pos != data.size()) {
        return parser.error(common::ParseError::Code::BadValue);
    }
    return std::move(value.value());
}

common::Result<std::optional<common::ByteSpan>, common::ParseError>
findTopLevelDictValue(common::ByteSpan data, std::string_view key,
                      const common::Limits& limits) {
    if (data.size() > limits.maxBytes) {
        return common::ParseError{common::ParseError::Code::TooLarge, 0};
    }
    if (data.empty() || data[0] != static_cast<std::uint8_t>('d')) {
        return common::ParseError{common::ParseError::Code::BadType, 0};
    }

    std::size_t pos = 1;
    std::size_t items = 0;
    common::ParseError parseError{};
    bool found = false;
    common::ByteSpan raw{};

    while (true) {
        if (pos >= data.size()) {
            return common::ParseError{common::ParseError::Code::Truncated, pos};
        }
        if (data[pos] == static_cast<std::uint8_t>('e')) {
            ++pos;
            break;
        }

        const std::size_t keyBegin = pos;
        std::size_t keyLength{};
        if (!scanString(data, pos, limits, keyLength, parseError)) {
            return parseError;
        }
        const std::size_t keyStart = stringContentStart(data, keyBegin);
        bool equal = keyLength == key.size();
        if (equal) {
            for (std::size_t i = 0; i < keyLength; ++i) {
                if (static_cast<char>(data[keyStart + i]) != key[i]) {
                    equal = false;
                    break;
                }
            }
        }

        const std::size_t valueStart = pos;
        if (!skipValue(data, pos, 1, limits, items, parseError)) {
            return parseError;
        }
        if (!found && equal) {
            raw = data.subspan(valueStart, pos - valueStart);
            found = true;
        }
    }

    if (pos != data.size()) {
        return common::ParseError{common::ParseError::Code::BadValue, pos};
    }
    if (!found) {
        return std::optional<common::ByteSpan>{};
    }
    return std::optional<common::ByteSpan>{raw};
}

} // namespace tortor::bencode
