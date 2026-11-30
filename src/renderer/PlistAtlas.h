#pragma once

#include <QImage>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>
#include <QVector>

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
};

// Normalizes a plist frame key for comparison: backslashes become slashes and
// leading slashes are stripped. Frame names in PlistAtlas are stored normalized.
QString normalizePlistFrameKey(const QString& key);

// Loads a TexturePacker/Cocos `.plist` atlas and its texture image.
// Returns false when the file cannot be read or is not valid XML.
bool loadPlistAtlas(const QString& absolutePlistPath,
                    PlistAtlas* atlas,
                    QString* errorOut = nullptr);

// True when the plist has a top-level "frames" section (i.e. is an atlas).
// Used to filter non-atlas plists out of discovery UIs.
bool plistHasFrames(const QString& absolutePlistPath);

// Looks up a frame by key (normalized internally), falling back to the
// basename for keys that include a subdirectory.
const PlistFrame* findPlistFrame(const PlistAtlas& atlas, const QString& frameKey);

// Reconstructs a frame using its frame/offset/sourceSize, matching the engine.
QImage reconstructPlistFrame(const PlistAtlas& atlas, const PlistFrame& frame);

} // namespace csdstudio::renderer
