#include "support/test_framework.hpp"

#include "metainfo/path_sanitize.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace {

using tortor::common::Limits;
using tortor::common::ParseError;

ParseError::Code sanitizeCode(const std::vector<std::string>& parts) {
    const auto result = tortor::metainfo::sanitizePath(parts, Limits{});
    return result.ok() ? ParseError::Code::None : result.error().code;
}

} // namespace

TEST(PathSanitize, AcceptsSafeRelativeComponents) {
    const auto result = tortor::metainfo::sanitizePath({"dir", "sub", "file.iso"}, Limits{});
    EXPECT_TRUE(result.ok());
    if (result.ok()) {
        EXPECT_EQ(result.value().components.size(), std::size_t{3});
        EXPECT_EQ(result.value().components[2], std::string("file.iso"));
    }
}

TEST(PathSanitize, RejectsTraversalAndAbsolutePaths) {
    EXPECT_EQ(sanitizeCode({"..", "evil"}), ParseError::Code::BadValue);
    EXPECT_EQ(sanitizeCode({"."}), ParseError::Code::BadValue);
    EXPECT_EQ(sanitizeCode({"/etc/passwd"}), ParseError::Code::BadValue);
    EXPECT_EQ(sanitizeCode({"C:evil"}), ParseError::Code::BadValue);
    EXPECT_EQ(sanitizeCode({"\\\\server\\share"}), ParseError::Code::BadValue);
    EXPECT_EQ(sanitizeCode({"dir/file"}), ParseError::Code::BadValue);
    EXPECT_EQ(sanitizeCode({"dir\\file"}), ParseError::Code::BadValue);
}

TEST(PathSanitize, RejectsReservedNamesStreamsAndWhitespace) {
    EXPECT_EQ(sanitizeCode({"CON.txt"}), ParseError::Code::BadValue);
    EXPECT_EQ(sanitizeCode({"com1"}), ParseError::Code::BadValue);
    EXPECT_EQ(sanitizeCode({"LPT9.log"}), ParseError::Code::BadValue);
    EXPECT_EQ(sanitizeCode({"file:"}), ParseError::Code::BadValue);
    EXPECT_EQ(sanitizeCode({"file."}), ParseError::Code::BadValue);
    EXPECT_EQ(sanitizeCode({" file"}), ParseError::Code::BadValue);
    EXPECT_EQ(sanitizeCode({std::string("a\tb")}), ParseError::Code::BadValue);
    EXPECT_EQ(sanitizeCode({"a*b"}), ParseError::Code::BadValue);
}

TEST(PathSanitize, RejectsEmptyAndOversizedPaths) {
    EXPECT_EQ(sanitizeCode({}), ParseError::Code::BadValue);
    EXPECT_EQ(sanitizeCode({""}), ParseError::Code::BadValue);

    const std::vector<std::string> tooMany(65, "a");
    Limits limits;
    limits.maxPathComponents = 64;
    const auto result = tortor::metainfo::sanitizePath(tooMany, limits);
    EXPECT_FALSE(result.ok());
    if (!result.ok()) {
        EXPECT_EQ(result.error().code, ParseError::Code::TooLarge);
    }
}

TEST(PathSanitize, SanitizesSingleName) {
    EXPECT_TRUE(tortor::metainfo::sanitizeName("ubuntu.iso", Limits{}).ok());
    EXPECT_FALSE(tortor::metainfo::sanitizeName("..", Limits{}).ok());
    EXPECT_FALSE(tortor::metainfo::sanitizeName("NUL", Limits{}).ok());
}

TEST(PathSanitize, ResolvesUnderRootOnly) {
    const std::filesystem::path root("D:/TorTor/save");
    const tortor::metainfo::SafePath safe{{"dir", "file.iso"}};
    const auto resolved = tortor::metainfo::resolveUnderRoot(safe, root);
    EXPECT_TRUE(tortor::metainfo::isUnderRoot(resolved, root));
    EXPECT_TRUE(tortor::metainfo::isUnderRoot(root / "file.iso", root));
    EXPECT_FALSE(tortor::metainfo::isUnderRoot(root / ".." / "evil", root));
    EXPECT_FALSE(tortor::metainfo::isUnderRoot(std::filesystem::path("D:/TorTor/saveother/x"), root));
}
