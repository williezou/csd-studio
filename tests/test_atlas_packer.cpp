#include "app/atlas/AtlasPacker.h"

#include <QDebug>

using namespace csdstudio::app;

namespace {

bool expect(bool condition, const char* message) {
    if (!condition) qCritical().noquote() << "FAILED:" << message;
    return condition;
}

bool hasOverlap(const AtlasPackResult& result) {
    for (int i = 0; i < result.placements.size(); ++i) {
        for (int j = i + 1; j < result.placements.size(); ++j) {
            if (result.placements.at(i).rect.intersects(result.placements.at(j).rect)) {
                return true;
            }
        }
    }
    return false;
}

const AtlasPackPlacement* placementFor(const AtlasPackResult& result, int sourceIndex) {
    for (const AtlasPackPlacement& placement : result.placements) {
        if (placement.sourceIndex == sourceIndex) return &placement;
    }
    return nullptr;
}

} // namespace

int main() {
    {
        QVector<AtlasPackItem> items;
        for (int i = 0; i < 4; ++i) items.push_back(AtlasPackItem{i, QSize(100, 100)});
        AtlasPackOptions options;
        options.maxWidth = 512;
        options.maxHeight = 512;
        options.padding = 0;
        options.allowRotation = true;
        const AtlasPackResult result = packAtlas(items, options);
        if (!expect(result.placements.size() == 4, "four placements")) return 1;
        if (!expect(result.overflow.isEmpty(), "no overflow")) return 1;
        if (!expect(!hasOverlap(result), "no overlap")) return 1;
        if (!expect(result.usedSize.width() >= 100, "used width")) return 1;
        if (!expect(result.usedSize.height() >= 100, "used height")) return 1;
        if (!expect(result.usedSize.width() <= 512 && result.usedSize.height() <= 512,
                    "used size within max")) {
            return 1;
        }
    }

    {
        QVector<AtlasPackItem> items;
        for (int i = 0; i < 4; ++i) items.push_back(AtlasPackItem{i, QSize(100, 100)});
        AtlasPackOptions options;
        options.maxWidth = 150;
        options.maxHeight = 150;
        options.padding = 0;
        options.allowRotation = true;
        const AtlasPackResult result = packAtlas(items, options);
        if (!expect(result.placements.size() == 1, "one placement in 150x150")) return 1;
        if (!expect(result.overflow.size() == 3, "three overflow")) return 1;
        if (!expect(result.usedSize == QSize(100, 100), "used 100x100")) return 1;
    }

    {
        const QVector<AtlasPackItem> items{AtlasPackItem{7, QSize(200, 100)}};
        AtlasPackOptions options;
        options.maxWidth = 120;
        options.maxHeight = 220;
        options.padding = 0;
        options.allowRotation = true;
        const AtlasPackResult rotated = packAtlas(items, options);
        const AtlasPackPlacement* placement = placementFor(rotated, 7);
        if (!expect(placement != nullptr, "rotation placement")) return 1;
        if (!expect(placement->rotated, "placement rotated")) return 1;
        if (!expect(placement->rect.size() == QSize(100, 200), "rotated rect size")) return 1;

        options.allowRotation = false;
        const AtlasPackResult unrotated = packAtlas(items, options);
        if (!expect(unrotated.placements.isEmpty(), "no placement without rotation")) return 1;
        if (!expect(unrotated.overflow.size() == 1, "overflow without rotation")) return 1;
    }

    {
        const QVector<AtlasPackItem> items{AtlasPackItem{0, QSize(100, 100)},
                                           AtlasPackItem{1, QSize(100, 100)}};
        AtlasPackOptions options;
        options.maxWidth = 512;
        options.maxHeight = 512;
        options.padding = 10;
        options.allowRotation = false;
        const AtlasPackResult result = packAtlas(items, options);
        if (!expect(result.placements.size() == 2, "two padded placements")) return 1;
        if (!expect(result.usedSize == QSize(220, 110), "padded used size")) return 1;
        if (!expect(!hasOverlap(result), "padded no overlap")) return 1;
    }

    return 0;
}
