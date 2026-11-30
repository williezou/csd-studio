#pragma once

#include <QHash>
#include <QImage>
#include <QVector>
#include <QWidget>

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

    QSize packedSize() const { return pack_.usedSize; }
    int overflowCount() const { return pack_.overflow.size(); }
    int missingCount() const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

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

    const core::WorkspacePaths& paths_;
    const SpriteSheetDocument* document_ = nullptr;
    QVector<Entry> entries_;
    QVector<int> selectedRows_;
    AtlasPackResult pack_;
    QHash<QString, QImage> imageCache_;
    QHash<QString, QRect> trimCache_;
};

} // namespace csdstudio::app
