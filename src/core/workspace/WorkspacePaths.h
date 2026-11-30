#pragma once

#include <filesystem>
#include <string>

namespace csdstudio::core {

class WorkspacePaths {
public:
    explicit WorkspacePaths(const std::filesystem::path& projectRoot);

    const std::filesystem::path& projectRoot() const { return projectRoot_; }
    const std::filesystem::path& csdRoot() const { return csdRoot_; }
    const std::filesystem::path& csbRoot() const { return csbRoot_; }
    const std::filesystem::path& engineRoot() const { return engineRoot_; }

    void setCsdRoot(const std::filesystem::path& csdRoot);

    // Maps cocosstudio/<rel>.csd -> res/<rel>.csb
    std::filesystem::path toCsbPath(const std::filesystem::path& csdFile) const;

    // Resolves a relative asset path (e.g. "tableGame/imageSet/bg.png" or "fonts/foo.ttf")
    // against csdRoot first, then csbRoot, then engine/res. Returns empty path if not found.
    std::filesystem::path resolveAsset(const std::string& relativePath) const;

    // Converts an absolute asset path inside csdRoot or csbRoot into a CSD-relative forward-slash path.
    std::string toRelativeAssetPath(const std::filesystem::path& absFile) const;

    // Auto-detects the csdstudio repo root walking upward from an executable or working directory.
    static std::filesystem::path detectProjectRoot(const std::filesystem::path& startDir);

private:
    std::filesystem::path projectRoot_;
    std::filesystem::path csdRoot_;
    std::filesystem::path csbRoot_;
    std::filesystem::path engineRoot_;
};

} // namespace csdstudio::core
