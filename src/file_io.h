#pragma once
#include <windows.h>
#include <filesystem>

namespace file_io {
// Write a sibling temporary file, then atomically replace the destination.
template <typename Write>
bool atomicReplace(const std::filesystem::path& path, Write&& write) {
    auto temporary = path;
    temporary += ".tmp";
    if (!write(temporary)) return false;
    return MoveFileExW(temporary.c_str(), path.c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}
}  // namespace file_io
