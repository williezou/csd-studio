#pragma once

#include <QString>

#include <filesystem>
#include <string>

namespace csdstudio {

// Qt <-> std::filesystem conversion for paths. QString::toStdString() is UTF-8,
// and std::filesystem::path(std::string) assumes the ANSI code page on Windows,
// so always go through u8path / u8string for file paths.
inline std::filesystem::path pathFromQString(const QString& text) {
    return std::filesystem::u8path(text.toStdString());
}

inline QString pathToQString(const std::filesystem::path& path) {
    // Qt APIs (QDir, QFileInfo, QDir::cleanPath) normalize paths to '/'.
    return QString::fromStdString(path.generic_u8string());
}

inline std::string pathToUtf8(const std::filesystem::path& path) {
    return path.u8string();
}

} // namespace csdstudio
