#pragma once

#include <QImage>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>

namespace csdstudio::app {

struct AtlasSourceImage {
    QImage source;
    QImage packed;
    QRect trimRect;

    bool isMissing() const { return source.isNull(); }
};

// Returns the opaque pixel bounds. Fully transparent images collapse to 1x1 so
// the packer can still place them (matching TexturePacker's trim behaviour).
QRect alphaBounds(const QImage& image);

// Loads an image and optionally trims transparent edges for packing.
AtlasSourceImage loadAtlasSourceImage(const QString& absolutePath, bool trimAlpha);

// Cocos/TexturePacker "offset" that reconstructs a trimmed sprite inside sourceSize.
QPoint plistTrimOffset(const QRect& trimRect, const QSize& sourceSize);

} // namespace csdstudio::app
