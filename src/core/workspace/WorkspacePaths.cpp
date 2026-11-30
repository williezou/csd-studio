#include "core/workspace/WorkspacePaths.h"

#include <algorithm>

namespace csdstudio::core {

namespace fs = std::filesystem;

WorkspacePaths::WorkspacePaths(const fs::path& projectRoot)
    : projectRoot_(fs::weakly_canonical(projectRoot)) {
    csdRoot_ = fs::weakly_canonical(projectRoot_ / ".." / "studioWorkspace" / "cocosstudio");
    csbRoot_ = fs::weakly_canonical(projectRoot_ / ".." / "studioWorkspace" / "res");
    engineRoot_ = fs::weakly_canonical(projectRoot_ / ".." / "engine");
}

void WorkspacePaths::setCsdRoot(const fs::path& csdRoot) {
    csdRoot_ = fs::weakly_canonical(csdRoot);
    if (csdRoot_.filename() == "cocosstudio") {
        fs::path siblingRes = csdRoot_.parent_path() / "res";
        if (fs::exists(siblingRes)) {
            csbRoot_ = fs::weakly_canonical(siblingRes);
        }
    }
}

fs::path WorkspacePaths::toCsbPath(const fs::path& csdFile) const {
    std::error_code ec;
    fs::path absCsd = fs::weakly_canonical(csdFile, ec);
    fs::path rel = fs::relative(absCsd, csdRoot_, ec);
    if (!ec && !rel.empty() && rel.native().rfind("..", 0) != 0) {
        fs::path out = csbRoot_ / rel;
        out.replace_extension(".csb");
        return out;
    }
    fs::path fallback = absCsd;
    fallback.replace_extension(".csb");
    return fallback;
}

fs::path WorkspacePaths::resolveAsset(const std::string& relativePath) const {
    if (relativePath.empty()) return {};
    std::string normalized = relativePath;
    std::replace(normalized.begin(), normalized.end(), '\\', '/');
    while (!normalized.empty() && normalized.front() == '/') {
        normalized.erase(normalized.begin());
    }

    std::error_code ec;
    for (const fs::path& base : {csdRoot_, csbRoot_, engineRoot_ / "res"}) {
        if (base.empty()) continue;
        fs::path candidate = base / normalized;
        if (fs::is_regular_file(candidate, ec)) {
            return candidate;
        }
    }
    return {};
}

std::string WorkspacePaths::toRelativeAssetPath(const fs::path& absFile) const {
    std::error_code ec;
    fs::path canon = fs::weakly_canonical(absFile, ec);
    for (const fs::path& base : {csdRoot_, csbRoot_}) {
        fs::path rel = fs::relative(canon, base, ec);
        if (!ec && !rel.empty() && rel.native().rfind("..", 0) != 0) {
            return rel.generic_string();
        }
    }
    return absFile.generic_string();
}

fs::path WorkspacePaths::detectProjectRoot(const fs::path& startDir) {
    std::error_code ec;
    fs::path cur = fs::weakly_canonical(startDir, ec);
    for (int depth = 0; depth < 8 && !cur.empty(); ++depth) {
        if (fs::exists(cur / "csd2csb" / "CMakeLists.txt", ec)) {
            return cur;
        }
        fs::path parent = cur.parent_path();
        if (parent == cur) break;
        cur = parent;
    }
    return startDir;
}

} // namespace csdstudio::core
