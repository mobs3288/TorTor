#pragma once

#include "bencode/value.hpp"

#include <string>

namespace tortor::bencode {

// Appends the canonical encoding (dict keys sorted, no redundant zeros).
void encode(const Value& value, std::string& out);
[[nodiscard]] std::string encode(const Value& value);

} // namespace tortor::bencode
