#pragma once

#include <filesystem>
#include <string>

namespace csdstudio::core {

// std::filesystem::path constructed from std::string interprets the bytes in the
// native narrow encoding on Windows (ANSI), which corrupts UTF-8 paths reported by
// Qt and stored in CSD files. All external path strings in this project are UTF-8,
// so convert through these helpers instead of the path(std::string) constructor.
inline std::filesystem::path pathFromUtf8(const std::string& text) {
    return std::filesystem::u8path(text);
}

inline std::string pathToUtf8(const std::filesystem::path& path) {
    return path.u8string();
}

inline std::string pathToGenericUtf8(const std::filesystem::path& path) {
    return path.generic_u8string();
}

} // namespace csdstudio::core
