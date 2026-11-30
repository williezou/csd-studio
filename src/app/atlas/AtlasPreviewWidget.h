#pragma once

#include <QHash>
#include <QImage>
#include <QRectF>
#include <QVector>
#include <QWidget>

#include <functional>

#include "app/atlas/AtlasPacker.h"

namespace csdstudio::core {
class WorkspacePaths;
}

namespace csdstudio::app {

class SpriteSheetDocument;

// Renders a MaxRects packing preview for a `.csi` SpriteSheet project.
class AtlasPreviewWidget : public QWidget {
public:
    explicit AtlasPreviewWidget(const core::WorkspacePaths& paths, QWidget* parent = nullptr);

    void setDocument(const SpriteSheetDocument& document);
    void setSelectedRows(const QVector<int>& rows);
    void clearImageCache();

    // Invoked when the user clicks a packed sprite (-1 for empty space).
    std::function<void(int row, Qt::KeyboardModifiers modifiers)> imageClicked;

    QSize packedSize() const { return pack_.usedSize; }
    int overflowCount() const { return pack_.overflow.size(); }
    int missingCount() const;

    // Smoke-test helper: local center of the first placement for `row`, or a null
    // point when that row is not packed.
    QPointF placementCenterForSmoke(int row) const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    struct Entry {
        QString path;
        QImage source;
        QImage packed;
        QRect trimRect;
        bool missing = false;
    };

    QImage loadImage(const QString& relativePath);
    void rebuild();
    QRectF atlasRect(double* scale) const;
    int rowAt(const QPointF& pos) const;

    const core::WorkspacePaths& paths_;
    const SpriteSheetDocument* document_ = nullptr;
    QVector<Entry> entries_;
    QVector<int> selectedRows_;
    int hoveredRow_ = -1;
    AtlasPackResult pack_;
    QHash<QString, QImage> imageCache_;
    QHash<QString, QRect> trimCache_;
};

} // namespace csdstudio::app
