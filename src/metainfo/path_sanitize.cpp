#include "metainfo/path_sanitize.hpp"

#include <algorithm>
#include <cctype>

namespace tortor::metainfo {
namespace {

bool isReservedName(std::string_view component) noexcept {
    const auto dot = component.find('.');
    const std::string_view base = component.substr(0, dot);
    std::string lower(base);
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    if (lower == "con" || lower == "prn" || lower == "aux" || lower == "nul" ||
        lower == "conin$" || lower == "conout$") {
        return true;
    }
    if (lower.size() == 4 && (lower.starts_with("com") || lower.starts_with("lpt"))) {
        const char digit = lower[3];
        return digit >= '1' && digit <= '9';
    }
    return false;
}

common::ParseError validateComponent(std::string_view component) {
    using Code = common::ParseError::Code;
    if (component.empty()) {
        return {Code::BadValue, 0};
    }
    if (component.size() > 255) {
        return {Code::TooLarge, 0};
    }
    if (component == "." || component == "..") {
        return {Code::BadValue, 0};
    }
    if (component.front() == ' ' || component.back() == ' ' || component.back() == '.') {
        return {Code::BadValue, 0};
    }

    for (const char raw : component) {
        const auto c = static_cast<unsigned char>(raw);
        if (c < 0x20 || c == 0x7f) {
            return {Code::BadValue, 0};
        }
        switch (c) {
        case '/':
        case '\\':
        case ':': // drive letters and NTFS alternate data streams
        case '<':
        case '>':
        case '"':
        case '|':
        case '?':
        case '*':
            return {Code::BadValue, 0};
        default:
            break;
        }
    }
    if (isReservedName(component)) {
        return {Code::BadValue, 0};
    }
    return {};
}

} // namespace

common::Result<SafePath, common::ParseError>
sanitizePath(const std::vector<std::string>& raw, const common::Limits& limits) {
    if (raw.empty()) {
        return common::ParseError{common::ParseError::Code::BadValue, 0};
    }
    if (raw.size() > limits.maxPathComponents) {
        return common::ParseError{common::ParseError::Code::TooLarge, 0};
    }
    SafePath safe;
    safe.components.reserve(raw.size());
    for (const auto& component : raw) {
        const auto error = validateComponent(component);
        if (error.code != common::ParseError::Code::None) {
            return error;
        }
        safe.components.push_back(component);
    }
    return safe;
}

common::Result<std::string, common::ParseError>
sanitizeName(std::string_view raw, const common::Limits& limits) {
    (void)limits;
    const auto error = validateComponent(raw);
    if (error.code != common::ParseError::Code::None) {
        return error;
    }
    return std::string(raw);
}

std::filesystem::path resolveUnderRoot(const SafePath& path,
                                       const std::filesystem::path& root) {
    std::filesystem::path result = root;
    for (const auto& component : path.components) {
        result /= component;
    }
    return result.lexically_normal();
}

bool isUnderRoot(const std::filesystem::path& candidate,
                 const std::filesystem::path& root) {
    const std::filesystem::path normalizedRoot = root.lexically_normal();
    const std::filesystem::path normalizedCandidate = candidate.lexically_normal();

    auto rootIt = normalizedRoot.begin();
    auto candidateIt = normalizedCandidate.begin();
    for (; rootIt != normalizedRoot.end(); ++rootIt, ++candidateIt) {
        if (candidateIt == normalizedCandidate.end() || *candidateIt != *rootIt) {
            return false;
        }
    }
    return true;
}

} // namespace tortor::metainfo
