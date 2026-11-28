#include "support/test_framework.hpp"

#include "storage/file_map.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

using tortor::storage::mapRange;

} // namespace

TEST(FileMap, RangeInsideSingleFile) {
    const auto segments = mapRange({100, 200}, 10, 20);
    EXPECT_EQ(segments.size(), std::size_t{1});
    if (segments.size() == 1) {
        EXPECT_EQ(segments[0].fileIndex, std::size_t{0});
        EXPECT_EQ(segments[0].offsetInFile, std::int64_t{10});
        EXPECT_EQ(segments[0].length, std::int64_t{20});
    }
}

TEST(FileMap, RangeCrossesFileBoundary) {
    // A block starting at byte 90 of a 100-byte file must continue at byte 0
    // of the next file. The old engine code used a negative offset here.
    const auto segments = mapRange({100, 200}, 90, 30);
    EXPECT_EQ(segments.size(), std::size_t{2});
    if (segments.size() == 2) {
        EXPECT_EQ(segments[0].fileIndex, std::size_t{0});
        EXPECT_EQ(segments[0].offsetInFile, std::int64_t{90});
        EXPECT_EQ(segments[0].length, std::int64_t{10});
        EXPECT_EQ(segments[1].fileIndex, std::size_t{1});
        EXPECT_EQ(segments[1].offsetInFile, std::int64_t{0});
        EXPECT_EQ(segments[1].length, std::int64_t{20});
    }
}

TEST(FileMap, RangeSpansSeveralFilesAndSkipsEmptyOnes) {
    const auto segments = mapRange({0, 10, 5, 0, 10}, 5, 15);
    EXPECT_EQ(segments.size(), std::size_t{3});
    if (segments.size() == 3) {
        EXPECT_EQ(segments[0].fileIndex, std::size_t{1});
        EXPECT_EQ(segments[0].offsetInFile, std::int64_t{5});
        EXPECT_EQ(segments[0].length, std::int64_t{5});
        EXPECT_EQ(segments[1].fileIndex, std::size_t{2});
        EXPECT_EQ(segments[1].offsetInFile, std::int64_t{0});
        EXPECT_EQ(segments[1].length, std::int64_t{5});
        EXPECT_EQ(segments[2].fileIndex, std::size_t{4});
        EXPECT_EQ(segments[2].offsetInFile, std::int64_t{0});
        EXPECT_EQ(segments[2].length, std::int64_t{5});
    }
}

TEST(FileMap, OffsetAtExactBoundaryStartsWithNextFile) {
    const auto segments = mapRange({10, 10}, 10, 5);
    EXPECT_EQ(segments.size(), std::size_t{1});
    if (segments.size() == 1) {
        EXPECT_EQ(segments[0].fileIndex, std::size_t{1});
        EXPECT_EQ(segments[0].offsetInFile, std::int64_t{0});
        EXPECT_EQ(segments[0].length, std::int64_t{5});
    }
}

TEST(FileMap, AllSegmentsCoverRequestedRange) {
    const std::vector<std::int64_t> files{512, 1024, 256, 2048};
    const auto segments = mapRange(files, 300, 2000);
    std::int64_t total = 0;
    for (const auto& segment : segments) total += segment.length;
    EXPECT_EQ(total, std::int64_t{2000});
}
