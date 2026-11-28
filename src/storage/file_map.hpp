#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace tortor::storage {

struct FileSegment {
    std::size_t fileIndex{0};
    std::int64_t offsetInFile{0};       // position inside the file
    std::int64_t offsetInRange{0};      // position inside the requested byte range
    std::int64_t length{0};
};

// Maps a byte range in the concatenated torrent stream onto its files.
// `offset` and `length` are global offsets; each returned segment is a slice
// of one file. Zero-length files are skipped.
inline std::vector<FileSegment> mapRange(const std::vector<std::int64_t>& fileLengths,
                                         std::int64_t offset, std::int64_t length) {
    std::vector<FileSegment> segments;
    std::int64_t cursor = 0;     // global offset of the current file's start
    std::int64_t consumed = 0;   // bytes of the requested range already mapped
    for (std::size_t i = 0; i < fileLengths.size() && consumed < length; ++i) {
        const std::int64_t fileLength = fileLengths[i];
        const std::int64_t globalCursor = offset + consumed;
        if (cursor + fileLength <= globalCursor) {
            cursor += fileLength;
            continue;
        }
        const std::int64_t withinFile = globalCursor - cursor;
        const std::int64_t chunk = std::min(length - consumed, fileLength - withinFile);
        if (chunk > 0) {
            segments.push_back({i, withinFile, consumed, chunk});
            consumed += chunk;
        }
        cursor += fileLength;
    }
    return segments;
}

} // namespace tortor::storage
