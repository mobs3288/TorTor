#pragma once

#include "common/result.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tortor::bencode {

// Bencode value (BEP 3). Dicts are stored as sorted key/value pairs so that
// re-encoding is canonical and byte-identical for valid inputs.
struct Value {
    enum class Kind { Integer, String, List, Dict };

    Kind kind{Kind::String};
    std::int64_t integer{};
    std::string str;
    std::vector<Value> list;
    std::vector<std::pair<std::string, Value>> dict;

    static Value makeInteger(std::int64_t value) {
        Value v;
        v.kind = Kind::Integer;
        v.integer = value;
        return v;
    }

    static Value makeString(std::string value) {
        Value v;
        v.kind = Kind::String;
        v.str = std::move(value);
        return v;
    }

    static Value makeList() {
        Value v;
        v.kind = Kind::List;
        return v;
    }

    static Value makeDict() {
        Value v;
        v.kind = Kind::Dict;
        return v;
    }

    [[nodiscard]] const Value* find(std::string_view key) const noexcept {
        if (kind != Kind::Dict) {
            return nullptr;
        }
        for (const auto& entry : dict) {
            if (entry.first == key) {
                return &entry.second;
            }
        }
        return nullptr;
    }
};

} // namespace tortor::bencode
