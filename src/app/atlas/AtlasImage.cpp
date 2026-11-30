#include "app/atlas/AtlasImage.h"

#include <QImageReader>

#include <algorithm>

namespace csdstudio::app {

QRect alphaBounds(const QImage& image) {
    if (image.isNull()) return QRect();
    if (!image.hasAlphaChannel()) return image.rect();

    QImage argb = image;
    if (argb.format() != QImage::Format_ARGB32 &&
        argb.format() != QImage::Format_ARGB32_Premultiplied) {
        argb = argb.convertToFormat(QImage::Format_ARGB32);
    }

    int minX = argb.width();
    int minY = argb.height();
    int maxX = -1;
    int maxY = -1;
    for (int y = 0; y < argb.height(); ++y) {
        const auto* row = reinterpret_cast<const QRgb*>(argb.constScanLine(y));
        for (int x = 0; x < argb.width(); ++x) {
            if (qAlpha(row[x]) == 0) continue;
            minX = std::min(minX, x);
            minY = std::min(minY, y);
            maxX = std::max(maxX, x);
            maxY = std::max(maxY, y);
        }
    }

    if (maxX < minX || maxY < minY) return QRect(0, 0, 1, 1);
    return QRect(minX, minY, maxX - minX + 1, maxY - minY + 1);
}

AtlasSourceImage loadAtlasSourceImage(const QString& absolutePath, bool trimAlpha) {
    AtlasSourceImage result;
    if (absolutePath.isEmpty()) return result;

    QImageReader reader(absolutePath);
    reader.setAutoTransform(true);
    result.source = reader.read();
    if (result.source.isNull()) return result;

    result.trimRect = trimAlpha ? alphaBounds(result.source) : result.source.rect();
    result.packed = result.source.copy(result.trimRect);
    return result;
}

QPoint plistTrimOffset(const QRect& trimRect, const QSize& sourceSize) {
    const int offsetX = trimRect.x() - (sourceSize.width() - trimRect.width()) / 2;
    const int offsetY = (sourceSize.height() - trimRect.height()) / 2 - trimRect.y();
    return QPoint(offsetX, offsetY);
}

} // namespace csdstudio::app
