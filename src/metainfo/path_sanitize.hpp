#pragma once

#include "common/result.hpp"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace tortor::metainfo {

// Components are always relative to the chosen save root. Absolute paths,
// drive letters, "..", reserved device names and separator characters are
// rejected before any filesystem call is made.
struct SafePath {
    std::vector<std::string> components;
};

[[nodiscard]] common::Result<SafePath, common::ParseError>
sanitizePath(const std::vector<std::string>& raw, const common::Limits& limits);

[[nodiscard]] common::Result<std::string, common::ParseError>
sanitizeName(std::string_view raw, const common::Limits& limits);

// Builds root/component/... and lexically normalizes. No component can escape
// the root because sanitizePath rejects parent references and separators.
[[nodiscard]] std::filesystem::path resolveUnderRoot(const SafePath& path,
                                                     const std::filesystem::path& root);

// Defense in depth: verifies that a candidate path is lexically under root.
[[nodiscard]] bool isUnderRoot(const std::filesystem::path& candidate,
                               const std::filesystem::path& root);

} // namespace tortor::metainfo
