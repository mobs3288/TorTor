#include "bencode/encode.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace tortor::bencode {

void encode(const Value& value, std::string& out) {
    switch (value.kind) {
    case Value::Kind::Integer:
        out.push_back('i');
        out += std::to_string(value.integer);
        out.push_back('e');
        break;
    case Value::Kind::String:
        out += std::to_string(value.str.size());
        out.push_back(':');
        out += value.str;
        break;
    case Value::Kind::List:
        out.push_back('l');
        for (const auto& item : value.list) {
            encode(item, out);
        }
        out.push_back('e');
        break;
    case Value::Kind::Dict: {
        std::vector<const std::pair<std::string, Value>*> entries;
        entries.reserve(value.dict.size());
        for (const auto& entry : value.dict) {
            entries.push_back(&entry);
        }
        std::sort(entries.begin(), entries.end(),
                  [](const auto* lhs, const auto* rhs) { return lhs->first < rhs->first; });
        out.push_back('d');
        for (const auto* entry : entries) {
            encode(Value::makeString(entry->first), out);
            encode(entry->second, out);
        }
        out.push_back('e');
        break;
    }
    }
}

std::string encode(const Value& value) {
    std::string out;
    encode(value, out);
    return out;
}

} // namespace tortor::bencode
