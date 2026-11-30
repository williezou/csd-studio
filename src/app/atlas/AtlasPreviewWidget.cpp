#include "app/atlas/AtlasPreviewWidget.h"

#include "app/atlas/AtlasImage.h"
#include "app/atlas/SpriteSheetDocument.h"
#include "core/workspace/WorkspacePaths.h"

#include <QImageReader>
#include <QPainter>
#include <QPaintEvent>
#include <QPixmap>
#include <QSet>
#include <QStringList>

#include <algorithm>

namespace csdstudio::app {

namespace {

QPixmap checkerTexture() {
    QPixmap checker(16, 16);
    checker.fill(QColor(QStringLiteral("#26272c")));
    QPainter painter(&checker);
    painter.fillRect(0, 0, 8, 8, QColor(QStringLiteral("#1c1d21")));
    painter.fillRect(8, 8, 8, 8, QColor(QStringLiteral("#1c1d21")));
    return checker;
}

} // namespace

AtlasPreviewWidget::AtlasPreviewWidget(const core::WorkspacePaths& paths, QWidget* parent)
    : QWidget(parent), paths_(paths) {
    setMinimumSize(320, 300);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void AtlasPreviewWidget::setDocument(const SpriteSheetDocument& document) {
    document_ = &document;
    rebuild();
}

void AtlasPreviewWidget::setSelectedRows(const QVector<int>& rows) {
    selectedRows_ = rows;
    update();
}

void AtlasPreviewWidget::clearImageCache() {
    imageCache_.clear();
    trimCache_.clear();
    if (document_) rebuild();
}

int AtlasPreviewWidget::missingCount() const {
    int count = 0;
    for (const Entry& entry : entries_) {
        if (entry.missing) ++count;
    }
    return count;
}

QImage AtlasPreviewWidget::loadImage(const QString& relativePath) {
    const auto cached = imageCache_.constFind(relativePath);
    if (cached != imageCache_.constEnd()) return cached.value();

    const std::filesystem::path resolved = paths_.resolveAsset(relativePath.toStdString());
    QImage image;
    if (!resolved.empty()) {
        QImageReader reader(QString::fromStdString(resolved.string()));
        reader.setAutoTransform(true);
        image = reader.read();
    }
    imageCache_.insert(relativePath, image);
    return image;
}

void AtlasPreviewWidget::rebuild() {
    entries_.clear();
    pack_ = AtlasPackResult{};
    if (!document_) {
        update();
        return;
    }

    const QVector<QString>& images = document_->images();
    entries_.reserve(images.size());
    const bool trimAlpha = document_->properties().allowTrim;

    QVector<AtlasPackItem> items;
    items.reserve(images.size());
    for (int i = 0; i < images.size(); ++i) {
        Entry entry;
        entry.path = images.at(i);
        entry.source = loadImage(entry.path);
        entry.missing = entry.source.isNull();
        if (!entry.missing) {
            if (trimAlpha) {
                auto cached = trimCache_.constFind(entry.path);
                if (cached == trimCache_.constEnd()) {
                    cached = trimCache_.insert(entry.path, alphaBounds(entry.source));
                }
                entry.trimRect = cached.value();
            } else {
                entry.trimRect = entry.source.rect();
            }
            entry.packed = entry.source.copy(entry.trimRect);
            items.push_back(AtlasPackItem{i, entry.packed.size()});
        }
        entries_.push_back(entry);
    }

    const CsiProperties& properties = document_->properties();
    AtlasPackOptions options;
    options.maxWidth = properties.maxWidth;
    options.maxHeight = properties.maxHeight;
    options.padding = properties.picturePadding;
    options.allowRotation = properties.allowRotation;
    pack_ = packAtlas(items, options);
    update();
}

QSize AtlasPreviewWidget::sizeHint() const {
    return QSize(560, 440);
}

QSize AtlasPreviewWidget::minimumSizeHint() const {
    return QSize(320, 300);
}

void AtlasPreviewWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.fillRect(rect(), QColor(QStringLiteral("#17181c")));

    const int margin = 16;
    const QRect headerRect(margin, 10, width() - margin * 2, 22);
    const QRect canvasArea = rect().adjusted(margin, 40, -margin, -margin);

    painter.setPen(QColor(QStringLiteral("#c8ccd4")));
    QFont headerFont = font();
    headerFont.setPointSizeF(headerFont.pointSizeF() + 0.5);
    headerFont.setBold(true);
    painter.setFont(headerFont);
    painter.drawText(headerRect, Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("图集打包预览 · MaxRects"));

    if (!document_ || entries_.isEmpty()) {
        painter.setPen(QColor(QStringLiteral("#8b909b")));
        painter.setFont(font());
        painter.drawText(canvasArea, Qt::AlignCenter,
                         QStringLiteral("添加或拖入图片后在此预览打包结果"));
        return;
    }

    const CsiProperties& properties = document_->properties();
    const int atlasWidth = std::max(1, properties.maxWidth);
    const int atlasHeight = std::max(1, properties.maxHeight);
    const double scale = std::min(
        static_cast<double>(canvasArea.width()) / atlasWidth,
        static_cast<double>(canvasArea.height()) / atlasHeight);
    if (scale <= 0.0) return;

    const QSizeF atlasSize(atlasWidth * scale, atlasHeight * scale);
    const QRectF atlasRect(
        canvasArea.x() + (canvasArea.width() - atlasSize.width()) / 2.0,
        canvasArea.y() + (canvasArea.height() - atlasSize.height()) / 2.0,
        atlasSize.width(), atlasSize.height());

    painter.fillRect(atlasRect, QBrush(checkerTexture()));
    painter.setPen(QPen(QColor(QStringLiteral("#4a4d57")), 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(atlasRect);

    if (pack_.usedSize.isValid() && !pack_.usedSize.isEmpty()) {
        const QRectF usedRect(atlasRect.x(), atlasRect.y(),
                              pack_.usedSize.width() * scale,
                              pack_.usedSize.height() * scale);
        QPen usedPen(QColor(QStringLiteral("#5f7fa8")), 1.0, Qt::DashLine);
        painter.setPen(usedPen);
        painter.drawRect(usedRect);
    }

    QSet<int> selected;
    for (int row : selectedRows_) selected.insert(row);
    for (const AtlasPackPlacement& placement : pack_.placements) {
        if (placement.sourceIndex < 0 || placement.sourceIndex >= entries_.size()) continue;
        const Entry& entry = entries_.at(placement.sourceIndex);
        const QRectF target(
            atlasRect.x() + placement.rect.x() * scale,
            atlasRect.y() + placement.rect.y() * scale,
            placement.rect.width() * scale,
            placement.rect.height() * scale);

        painter.save();
        if (placement.rotated) {
            painter.translate(target.center());
            painter.rotate(90.0);
            const QSizeF drawSize(target.height(), target.width());
            const QRectF drawRect(-drawSize.width() / 2.0, -drawSize.height() / 2.0,
                                  drawSize.width(), drawSize.height());
            painter.drawImage(drawRect, entry.packed);
        } else {
            painter.drawImage(target, entry.packed);
        }
        painter.restore();

        const bool isSelected = selected.contains(placement.sourceIndex);
        painter.setPen(QPen(isSelected ? QColor(QStringLiteral("#ffb454"))
                                      : QColor(255, 255, 255, 58),
                            isSelected ? 2.0 : 0.8));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(target.adjusted(0.5, 0.5, -0.5, -0.5));
    }

    painter.setFont(font());
    QStringList warnings;
    if (missingCount() > 0) {
        warnings << QStringLiteral("缺少 %1 张源图").arg(missingCount());
    }
    if (overflowCount() > 0) {
        warnings << QStringLiteral("%1 张超出 MaxSize").arg(overflowCount());
    }
    if (!warnings.isEmpty()) {
        painter.setPen(QColor(QStringLiteral("#ff7b72")));
        painter.drawText(headerRect, Qt::AlignRight | Qt::AlignVCenter,
                         warnings.join(QStringLiteral(" · ")));
    } else {
        painter.setPen(QColor(QStringLiteral("#8b909b")));
        painter.drawText(headerRect, Qt::AlignRight | Qt::AlignVCenter,
                         QStringLiteral("%1 / %2 × %3")
                             .arg(pack_.placements.size())
                             .arg(properties.maxWidth)
                             .arg(properties.maxHeight));
    }
}

} // namespace csdstudio::app
