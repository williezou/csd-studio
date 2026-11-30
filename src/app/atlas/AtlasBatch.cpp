#include "app/atlas/AtlasBatch.h"

#include <QDir>
#include <QDirIterator>

#include "app/atlas/AtlasExporter.h"
#include "app/atlas/SpriteSheetDocument.h"
#include "core/workspace/WorkspacePaths.h"

namespace csdstudio::app {

AtlasBatchResult generateAllAtlases(const core::WorkspacePaths& paths,
                                    const AtlasBatchOptions& options) {
    AtlasBatchResult result;
    if (paths.csdRoot().empty() || paths.csbRoot().empty()) return result;

    QStringList csiFiles;
    QDirIterator it(QString::fromStdString(paths.csdRoot().string()),
                    {QStringLiteral("*.csi")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) csiFiles.append(it.next());
    csiFiles.sort(Qt::CaseInsensitive);

    for (int i = 0; i < csiFiles.size(); ++i) {
        const QString& csiPath = csiFiles[i];
        if (options.onProgress && !options.onProgress(i, csiFiles.size(), csiPath)) {
            result.canceled = true;
            break;
        }

        AtlasBatchEntry entry;
        entry.csiPath = csiPath;

        SpriteSheetDocument document;
        QString error;
        if (!document.loadFromFile(csiPath, &error)) {
            entry.error = error;
            result.entries.push_back(entry);
            ++result.failed;
            continue;
        }

        const AtlasExportResult exported =
            exportAtlas(document, paths, options.overwriteExisting);
        entry.ok = exported.ok;
        entry.error = exported.error;
        entry.plistPath = exported.plistPath;
        entry.side = exported.side;
        entry.spriteCount = exported.spriteCount;
        result.entries.push_back(entry);
        if (entry.ok) {
            ++result.succeeded;
        } else {
            ++result.failed;
        }
    }
    return result;
}

} // namespace csdstudio::app
