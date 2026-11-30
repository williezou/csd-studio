#include "app/atlas/AtlasPacker.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace csdstudio::app {

namespace {

struct PackRect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    int right() const { return x + w; }
    int bottom() const { return y + h; }
    int area() const { return w * h; }
};

bool intersects(const PackRect& a, const PackRect& b) {
    return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
}

bool contains(const PackRect& outer, const PackRect& inner) {
    return inner.x >= outer.x && inner.y >= outer.y &&
        inner.right() <= outer.right() && inner.bottom() <= outer.bottom();
}

void pruneFreeRects(QVector<PackRect>& freeRects) {
    QVector<bool> remove(freeRects.size(), false);
    for (int i = 0; i < freeRects.size(); ++i) {
        if (remove.at(i)) continue;
        for (int j = i + 1; j < freeRects.size(); ++j) {
            if (remove.at(j)) continue;
            if (contains(freeRects.at(i), freeRects.at(j))) {
                remove[j] = true;
            } else if (contains(freeRects.at(j), freeRects.at(i))) {
                remove[i] = true;
                break;
            }
        }
    }

    QVector<PackRect> kept;
    kept.reserve(freeRects.size());
    for (int i = 0; i < freeRects.size(); ++i) {
        if (!remove.at(i)) kept.push_back(freeRects.at(i));
    }
    freeRects = std::move(kept);
}

struct Candidate {
    int freeIndex = -1;
    bool rotated = false;
    int cellWidth = 0;
    int cellHeight = 0;
    qint64 scoreShort = std::numeric_limits<qint64>::max();
    qint64 scoreLong = std::numeric_limits<qint64>::max();
};

} // namespace

AtlasPackResult packAtlas(const QVector<AtlasPackItem>& items,
                          const AtlasPackOptions& options) {
    AtlasPackResult result;
    const int maxWidth = std::max(1, options.maxWidth);
    const int maxHeight = std::max(1, options.maxHeight);
    const int padding = std::max(0, options.padding);

    QVector<AtlasPackItem> ordered = items;
    std::sort(ordered.begin(), ordered.end(), [](const AtlasPackItem& a, const AtlasPackItem& b) {
        const int aLong = std::max(a.size.width(), a.size.height());
        const int bLong = std::max(b.size.width(), b.size.height());
        if (aLong != bLong) return aLong > bLong;
        const int aArea = a.size.width() * a.size.height();
        const int bArea = b.size.width() * b.size.height();
        if (aArea != bArea) return aArea > bArea;
        return a.sourceIndex < b.sourceIndex;
    });

    QVector<PackRect> freeRects{PackRect{0, 0, maxWidth, maxHeight}};
    int usedWidth = 0;
    int usedHeight = 0;

    for (const AtlasPackItem& item : ordered) {
        const int imageWidth = std::max(1, item.size.width());
        const int imageHeight = std::max(1, item.size.height());

        Candidate best;
        for (int i = 0; i < freeRects.size(); ++i) {
            const PackRect& free = freeRects.at(i);
            for (int orientation = 0; orientation < 2; ++orientation) {
                const bool rotated = orientation == 1;
                if (rotated && !options.allowRotation) break;
                if (rotated && imageWidth == imageHeight) continue;

                const int imageW = rotated ? imageHeight : imageWidth;
                const int imageH = rotated ? imageWidth : imageHeight;
                const int cellW = imageW + padding;
                const int cellH = imageH + padding;
                if (cellW > free.w || cellH > free.h) continue;

                const qint64 leftoverW = free.w - cellW;
                const qint64 leftoverH = free.h - cellH;
                const qint64 scoreShort = std::min(leftoverW, leftoverH);
                const qint64 scoreLong = std::max(leftoverW, leftoverH);
                if (scoreShort < best.scoreShort ||
                    (scoreShort == best.scoreShort && scoreLong < best.scoreLong)) {
                    best.freeIndex = i;
                    best.rotated = rotated;
                    best.cellWidth = cellW;
                    best.cellHeight = cellH;
                    best.scoreShort = scoreShort;
                    best.scoreLong = scoreLong;
                }
            }
        }

        if (best.freeIndex < 0) {
            result.overflow.push_back(item.sourceIndex);
            continue;
        }

        const PackRect chosen = freeRects.at(best.freeIndex);
        const PackRect cell{chosen.x, chosen.y, best.cellWidth, best.cellHeight};

        QVector<PackRect> next;
        next.reserve(freeRects.size() + 4);
        for (const PackRect& free : freeRects) {
            if (!intersects(free, cell)) {
                next.push_back(free);
                continue;
            }
            if (cell.x > free.x) {
                next.push_back(PackRect{free.x, free.y, cell.x - free.x, free.h});
            }
            if (cell.right() < free.right()) {
                next.push_back(PackRect{cell.right(), free.y, free.right() - cell.right(), free.h});
            }
            if (cell.y > free.y) {
                next.push_back(PackRect{free.x, free.y, free.w, cell.y - free.y});
            }
            if (cell.bottom() < free.bottom()) {
                next.push_back(PackRect{free.x, cell.bottom(), free.w, free.bottom() - cell.bottom()});
            }
        }
        pruneFreeRects(next);
        freeRects = std::move(next);

        AtlasPackPlacement placement;
        placement.sourceIndex = item.sourceIndex;
        placement.rect = QRect(cell.x + padding / 2, cell.y + padding / 2,
                               best.rotated ? imageHeight : imageWidth,
                               best.rotated ? imageWidth : imageHeight);
        placement.rotated = best.rotated;
        result.placements.push_back(placement);

        usedWidth = std::max(usedWidth, cell.right());
        usedHeight = std::max(usedHeight, cell.bottom());
    }

    result.usedSize = QSize(usedWidth, usedHeight);
    return result;
}

} // namespace csdstudio::app
