#pragma once
#include <windows.h>
#include <filesystem>

namespace file_io {
// Write a sibling temporary file, then atomically replace the destination.
template <typename Write>
bool atomicReplace(const std::filesystem::path& path, Write&& write) {
    auto temporary = path;
    temporary += ".tmp";
    std::error_code ignored;
    if (!write(temporary)) {
        std::filesystem::remove(temporary, ignored);
        return false;
    }
    if (MoveFileExW(temporary.c_str(), path.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0) {
        std::filesystem::remove(temporary, ignored);
        return false;
    }
    return true;
}
}  // namespace file_io
