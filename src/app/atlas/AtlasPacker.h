#pragma once

#include <QRect>
#include <QSize>
#include <QVector>

namespace csdstudio::app {

struct AtlasPackItem {
    int sourceIndex = -1;
    QSize size;
};

struct AtlasPackOptions {
    int maxWidth = 1024;
    int maxHeight = 512;
    int padding = 2;
    bool allowRotation = true;
};

struct AtlasPackPlacement {
    int sourceIndex = -1;
    QRect rect;
    bool rotated = false;
};

struct AtlasPackResult {
    QVector<AtlasPackPlacement> placements;
    QVector<int> overflow;
    QSize usedSize;
};

// Lightweight MaxRects packer used only for the editor preview.
AtlasPackResult packAtlas(const QVector<AtlasPackItem>& items,
                          const AtlasPackOptions& options);

} // namespace csdstudio::app
