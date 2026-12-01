#pragma once

#include <QImage>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>
#include <QVector>
#include <cstddef>
#include <string>
#include <unordered_map>

namespace csdstudio::renderer {

struct PlistFrame {
    QString name;
    QRect rect;
    QPoint offset;
    QSize sourceSize;
    bool rotated = false;
};

struct PlistAtlas {
    QImage image;
    QString textureFileName;
    QVector<PlistFrame> frames;
    // Frame name -> index, built once when the atlas is parsed. Large atlases
    // are looked up by many sprites on every repaint, so a linear scan here
    // turns into O(sprites * frames).
    std::unordered_map<std::string, int> frameIndex;
};

// Normalizes a plist frame key for comparison: backslashes become slashes and
// leading slashes are stripped. Frame names in PlistAtlas are stored normalized.
QString normalizePlistFrameKey(const QString& key);

// Loads a TexturePacker/Cocos `.plist` atlas. Returns false when the file cannot
// be read or is not valid XML. `loadTexture` can be false when only the frame
// metadata is needed (resource-tree expansion), avoiding a full PNG decode.
bool loadPlistAtlas(const QString& absolutePlistPath,
                    PlistAtlas* atlas,
                    QString* errorOut = nullptr,
                    bool loadTexture = true);

// True when the plist has a top-level "frames" section (i.e. is an atlas).
// Used to filter non-atlas plists out of discovery UIs.
bool plistHasFrames(const QString& absolutePlistPath);

// Looks up a frame by key (normalized internally), falling back to the
// basename for keys that include a subdirectory.
const PlistFrame* findPlistFrame(const PlistAtlas& atlas, const QString& frameKey);

// Reconstructs a frame using its frame/offset/sourceSize, matching the engine.
QImage reconstructPlistFrame(const PlistAtlas& atlas, const PlistFrame& frame);

} // namespace csdstudio::renderer
