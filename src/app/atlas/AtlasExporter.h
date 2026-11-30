#pragma once

#include <QString>

namespace csdstudio::core {
class WorkspacePaths;
}

namespace csdstudio::app {

class SpriteSheetDocument;

struct AtlasExportResult {
    bool ok = false;
    QString error;
    QString texturePath;
    QString plistPath;
    int side = 0;
    int spriteCount = 0;
};

// Maps `<cocosstudio>/<rel>/<name>.csi` to `<res>/<rel>/<name>` (extension omitted).
QString atlasOutputBasePath(const SpriteSheetDocument& document,
                            const core::WorkspacePaths& paths,
                            QString* errorOut = nullptr);

// Packs the current document and writes PNG/JPG + Cocos/TexturePacker plist.
// The texture is always square with the document's selected side (128..4096).
AtlasExportResult exportAtlas(const SpriteSheetDocument& document,
                              const core::WorkspacePaths& paths,
                              bool overwriteExisting = false);

} // namespace csdstudio::app
