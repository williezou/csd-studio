#pragma once

#include <QString>
#include <QVector>
#include <functional>

namespace csdstudio::core {
class WorkspacePaths;
}

namespace csdstudio::app {

struct AtlasBatchEntry {
    QString csiPath;
    QString plistPath;
    QString error;
    int side = 0;
    int spriteCount = 0;
    bool ok = false;
};

struct AtlasBatchResult {
    QVector<AtlasBatchEntry> entries;
    int succeeded = 0;
    int failed = 0;
    bool canceled = false;
};

struct AtlasBatchOptions {
    bool overwriteExisting = true;
    // Called before each .csi export. Returning false cancels the remaining work.
    std::function<bool(int done, int total, const QString& csiPath)> onProgress;
};

// Regenerates every `.csi` under the mounted cocosstudio root into the res root.
AtlasBatchResult generateAllAtlases(const core::WorkspacePaths& paths,
                                    const AtlasBatchOptions& options = {});

} // namespace csdstudio::app
