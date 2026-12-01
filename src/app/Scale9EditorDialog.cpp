#include "app/Scale9EditorDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFontMetrics>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <functional>

namespace csdstudio::app {

namespace {

void drawCheckerboard(QPainter& p, const QRectF& rect) {
    if (rect.isEmpty()) return;
    p.save();
    p.setClipRect(rect);
    constexpr double cell = 8.0;
    const int cols = static_cast<int>(std::ceil(rect.width() / cell));
    const int rows = static_cast<int>(std::ceil(rect.height() / cell));
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < cols; ++x) {
            p.fillRect(QRectF(rect.left() + x * cell, rect.top() + y * cell, cell, cell),
                       ((x + y) % 2 == 0) ? QColor(70, 72, 78) : QColor(50, 52, 57));
        }
    }
    p.restore();
}

// Shared nine-patch math with SceneViewport: corners stay at source size, edges stretch
// along one axis, and the center stretches both ways.
void drawNinePatch(QPainter& p,
                   const QImage& image,
                   const QRectF& dest,
                   int left,
                   int right,
                   int top,
                   int bottom,
                   bool enabled) {
    if (image.isNull() || dest.width() <= 0.0 || dest.height() <= 0.0) return;
    if (!enabled) {
        p.drawImage(dest, image);
        return;
    }

    const int sw = image.width();
    const int sh = image.height();
    const int l = std::clamp(left, 0, sw);
    const int r = std::clamp(right, 0, sw - l);
    const int t = std::clamp(top, 0, sh);
    const int b = std::clamp(bottom, 0, sh - t);
    const double cw = sw - l - r;
    const double ch = sh - t - b;

    const double dw = dest.width();
    const double dh = dest.height();
    double dl = l;
    double dr = r;
    double dt = t;
    double db = b;
    if (dl + dr > dw && (dl + dr) > 0.0) {
        const double ratio = dw / (dl + dr);
        dl *= ratio;
        dr *= ratio;
    }
    if (dt + db > dh && (dt + db) > 0.0) {
        const double ratio = dh / (dt + db);
        dt *= ratio;
        db *= ratio;
    }
    const double dcw = std::max(0.0, dw - dl - dr);
    const double dch = std::max(0.0, dh - dt - db);

    const double sx[4] = {0.0, static_cast<double>(l), static_cast<double>(l) + cw,
                          static_cast<double>(sw)};
    const double sy[4] = {0.0, static_cast<double>(t), static_cast<double>(t) + ch,
                          static_cast<double>(sh)};
    const double dx[4] = {0.0, dl, dl + dcw, dw};
    const double dy[4] = {0.0, dt, dt + dch, dh};

    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            const double srcW = sx[col + 1] - sx[col];
            const double srcH = sy[row + 1] - sy[row];
            const double dstW = dx[col + 1] - dx[col];
            const double dstH = dy[row + 1] - dy[row];
            if (srcW <= 0.0 || srcH <= 0.0 || dstW <= 0.0 || dstH <= 0.0) continue;
            p.drawImage(QRectF(dest.left() + dx[col], dest.top() + dy[row], dstW, dstH),
                        image,
                        QRectF(sx[col], sy[row], srcW, srcH));
        }
    }
}

} // namespace

// ---------------------------------------------------------------------------
// Source canvas: zoomable pixel view with four draggable inset guides.
// ---------------------------------------------------------------------------
class Scale9EditorDialog::Canvas : public QWidget {
public:
    explicit Canvas(const QImage& image, QWidget* parent = nullptr)
        : QWidget(parent), image_(image) {
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
        setMinimumSize(420, 360);
        setCursor(Qt::CrossCursor);
        scale_ = fitScale();
    }

    std::function<void(int, int, int, int)> edgesChanged;

    void setEdges(int left, int right, int top, int bottom) {
        const int w = image_.width();
        const int h = image_.height();
        left_ = std::clamp(left, 0, w);
        right_ = std::clamp(right, 0, w);
        top_ = std::clamp(top, 0, h);
        bottom_ = std::clamp(bottom, 0, h);
        update();
    }

    void resetView() {
        customZoom_ = false;
        scale_ = fitScale();
        offset_ = QPointF(0.0, 0.0);
        update();
    }

    void setZoom(double zoom) {
        if (image_.isNull()) return;
        const double next = std::clamp(zoom, minScale(), 64.0);
        if (std::abs(next - scale_) < 1e-6) return;
        const QPointF center(width() / 2.0, height() / 2.0);
        const QRectF before = imageRect();
        const QPointF imagePoint((center.x() - before.left()) / scale_,
                                 (center.y() - before.top()) / scale_);
        scale_ = next;
        customZoom_ = true;
        const QRectF after = imageRect();
        offset_ += center - QPointF(after.left() + imagePoint.x() * scale_,
                                    after.top() + imagePoint.y() * scale_);
        update();
    }

    void stepZoom(double factor) { setZoom(scale_ * factor); }

    double scale() const { return scale_; }

    QSize sizeHint() const override { return {560, 460}; }

protected:
    void resizeEvent(QResizeEvent* event) override {
        QWidget::resizeEvent(event);
        if (!customZoom_) {
            scale_ = fitScale();
            offset_ = QPointF(0.0, 0.0);
            update();
        }
    }

    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), QColor(QStringLiteral("#17181c")));

        if (image_.isNull()) {
            p.setPen(QColor(QStringLiteral("#8b909b")));
            p.drawText(rect(), Qt::AlignCenter, QStringLiteral("没有可用的源图"));
            return;
        }

        const QRectF r = imageRect();
        drawCheckerboard(p, r);
        p.setRenderHint(QPainter::SmoothPixmapTransform, scale_ < 4.0);
        p.drawImage(r, image_);

        // Nine-slice bands. Draw top/bottom across the full width first, then the
        // left/right strips between them so translucent corners are not darkened twice.
        const double w = image_.width();
        const double h = image_.height();
        const QColor band(255, 166, 46, 52);
        p.setPen(Qt::NoPen);
        p.setBrush(band);
        if (top_ > 0) p.drawRect(QRectF(r.left(), r.top(), r.width(), top_ * scale_));
        if (bottom_ > 0) {
            p.drawRect(QRectF(r.left(), r.top() + (h - bottom_) * scale_, r.width(),
                              bottom_ * scale_));
        }
        const double midY = r.top() + top_ * scale_;
        const double midH = std::max(0.0, (h - top_ - bottom_) * scale_);
        if (left_ > 0) p.drawRect(QRectF(r.left(), midY, left_ * scale_, midH));
        if (right_ > 0) {
            p.drawRect(QRectF(r.left() + (w - right_) * scale_, midY, right_ * scale_, midH));
        }

        // Pixel grid: only useful once a source pixel is comfortably large.
        if (scale_ >= 6.0) {
            p.setPen(QPen(QColor(255, 255, 255, 34), 0.0));
            const int cols = image_.width();
            const int rows = image_.height();
            for (int x = 1; x < cols; ++x) {
                const double px = r.left() + x * scale_;
                p.drawLine(QPointF(px, r.top()), QPointF(px, r.bottom()));
            }
            for (int y = 1; y < rows; ++y) {
                const double py = r.top() + y * scale_;
                p.drawLine(QPointF(r.left(), py), QPointF(r.right(), py));
            }
        }

        p.setPen(QPen(QColor(QStringLiteral("#4a4d57")), 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawRect(r);

        // Center region outline.
        p.setPen(QPen(QColor(255, 186, 80, 140), 1.0, Qt::DashLine));
        const QRectF centerRect(r.left() + left_ * scale_, r.top() + top_ * scale_,
                                std::max(0.0, (w - left_ - right_) * scale_),
                                std::max(0.0, (h - top_ - bottom_) * scale_));
        p.drawRect(centerRect);

        // Guides + handles. A dark halo keeps them legible on any artwork; the bright
        // amber line stays visible over both light and dark textures.
        const QColor accent(QStringLiteral("#ffb020"));
        const double lx = r.left() + left_ * scale_;
        const double rx = r.left() + (w - right_) * scale_;
        const double ty = r.top() + top_ * scale_;
        const double by = r.top() + (h - bottom_) * scale_;
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0, 0, 0, 170), 4.0));
        p.drawLine(QPointF(lx, r.top()), QPointF(lx, r.bottom()));
        p.drawLine(QPointF(rx, r.top()), QPointF(rx, r.bottom()));
        p.drawLine(QPointF(r.left(), ty), QPointF(r.right(), ty));
        p.drawLine(QPointF(r.left(), by), QPointF(r.right(), by));
        p.setPen(QPen(accent, 1.6));
        p.drawLine(QPointF(lx, r.top()), QPointF(lx, r.bottom()));
        p.drawLine(QPointF(rx, r.top()), QPointF(rx, r.bottom()));
        p.drawLine(QPointF(r.left(), ty), QPointF(r.right(), ty));
        p.drawLine(QPointF(r.left(), by), QPointF(r.right(), by));

        const QPointF handles[4] = {{lx, r.center().y()},
                                    {rx, r.center().y()},
                                    {r.center().x(), ty},
                                    {r.center().x(), by}};
        p.setPen(QPen(QColor(0, 0, 0, 170), 2.0));
        p.setBrush(accent);
        for (const QPointF& handle : handles) {
            p.drawEllipse(handle, 4.5, 4.5);
        }

        auto drawChip = [&](const QString& text, const QPointF& center) {
            const QFontMetrics fm(font());
            QRectF box(0.0, 0.0, fm.horizontalAdvance(text) + 10.0, fm.height() + 4.0);
            box.moveCenter(center);
            box.moveLeft(std::clamp(box.left(), 4.0, width() - box.width() - 4.0));
            box.moveTop(std::clamp(box.top(), 4.0, height() - box.height() - 4.0));
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(16, 20, 28, 215));
            p.drawRoundedRect(box, 4.0, 4.0);
            p.setPen(QColor(QStringLiteral("#d8ecff")));
            p.drawText(box, Qt::AlignCenter, text);
        };
        drawChip(QStringLiteral("L %1").arg(left_), QPointF(lx, r.top() + 14.0));
        drawChip(QStringLiteral("R %1").arg(right_), QPointF(rx, r.top() + 14.0));
        drawChip(QStringLiteral("T %1").arg(top_), QPointF(r.center().x(), ty));
        drawChip(QStringLiteral("B %1").arg(bottom_), QPointF(r.center().x(), by));

        if (hoverPixel_.x() >= 0) {
            drawChip(QStringLiteral("%1, %2").arg(hoverPixel_.x()).arg(hoverPixel_.y()),
                     QPointF(r.left() + 40.0, r.bottom() - 14.0));
        }
        drawChip(QStringLiteral("%1%").arg(qRound(scale_ * 100.0)),
                 QPointF(r.right() - 30.0, r.bottom() - 14.0));
    }

    void mousePressEvent(QMouseEvent* event) override {
        const QPointF pos = event->position();
        if (event->button() == Qt::MiddleButton ||
            (event->button() == Qt::LeftButton && (spaceHeld_ || hitTest(pos) == Guide::None))) {
            panning_ = true;
            lastPos_ = pos;
            setCursor(Qt::ClosedHandCursor);
            event->accept();
            return;
        }
        if (event->button() == Qt::LeftButton) {
            dragging_ = hitTest(pos);
            if (dragging_ != Guide::None) {
                applyDrag(pos);
                event->accept();
                return;
            }
        }
        QWidget::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        const QPointF pos = event->position();
        if (panning_) {
            offset_ += pos - lastPos_;
            lastPos_ = pos;
            update();
            event->accept();
            return;
        }
        if (dragging_ != Guide::None) {
            applyDrag(pos);
            event->accept();
            return;
        }

        const QRectF r = imageRect();
        int hx = -1;
        int hy = -1;
        if (!r.isEmpty() && r.contains(pos)) {
            hx = std::clamp(static_cast<int>((pos.x() - r.left()) / scale_), 0,
                            image_.width() - 1);
            hy = std::clamp(static_cast<int>((pos.y() - r.top()) / scale_), 0,
                            image_.height() - 1);
        }
        if (hoverPixel_ != QPoint(hx, hy)) {
            hoverPixel_ = QPoint(hx, hy);
            update();
        }

        switch (hitTest(pos)) {
        case Guide::Left:
        case Guide::Right:
            setCursor(Qt::SizeHorCursor);
            break;
        case Guide::Top:
        case Guide::Bottom:
            setCursor(Qt::SizeVerCursor);
            break;
        case Guide::None:
            setCursor(Qt::CrossCursor);
            break;
        }
        QWidget::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton || event->button() == Qt::MiddleButton) {
            panning_ = false;
            dragging_ = Guide::None;
            setCursor(Qt::CrossCursor);
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && hitTest(event->position()) == Guide::None) {
            resetView();
            event->accept();
            return;
        }
        QWidget::mouseDoubleClickEvent(event);
    }

    void wheelEvent(QWheelEvent* event) override {
        if (image_.isNull()) return;
        const double steps = event->angleDelta().y() / 120.0;
        if (steps == 0.0) return;
        const double factor = std::pow(1.2, steps);
        const double next = std::clamp(scale_ * factor, minScale(), 64.0);
        if (std::abs(next - scale_) < 1e-6) return;

        const QRectF before = imageRect();
        const QPointF imagePoint((event->position().x() - before.left()) / scale_,
                                 (event->position().y() - before.top()) / scale_);
        scale_ = next;
        customZoom_ = true;
        const QRectF after = imageRect();
        offset_ += event->position() -
                   QPointF(after.left() + imagePoint.x() * scale_,
                           after.top() + imagePoint.y() * scale_);
        update();
        event->accept();
    }

    void keyPressEvent(QKeyEvent* event) override {
        if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
            spaceHeld_ = true;
            setCursor(Qt::OpenHandCursor);
            event->accept();
            return;
        }
        QWidget::keyPressEvent(event);
    }

    void keyReleaseEvent(QKeyEvent* event) override {
        if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
            spaceHeld_ = false;
            setCursor(Qt::CrossCursor);
            event->accept();
            return;
        }
        QWidget::keyReleaseEvent(event);
    }

    void leaveEvent(QEvent* event) override {
        if (hoverPixel_ != QPoint(-1, -1)) {
            hoverPixel_ = QPoint(-1, -1);
            update();
        }
        QWidget::leaveEvent(event);
    }

private:
    enum class Guide { None, Left, Right, Top, Bottom };

    double fitScale() const {
        if (image_.isNull() || width() <= 0 || height() <= 0) return 1.0;
        const double sx = (width() * 0.9) / image_.width();
        const double sy = (height() * 0.9) / image_.height();
        return std::max(0.05, std::min(sx, sy));
    }

    double minScale() const {
        return std::max(0.02, fitScale() * 0.1);
    }

    QRectF imageRect() const {
        const double w = image_.width() * scale_;
        const double h = image_.height() * scale_;
        return QRectF(width() / 2.0 - w / 2.0 + offset_.x(),
                      height() / 2.0 - h / 2.0 + offset_.y(), w, h);
    }

    Guide hitTest(const QPointF& pos) const {
        if (image_.isNull()) return Guide::None;
        const QRectF r = imageRect();
        constexpr double tolerance = 6.0;
        const double lx = r.left() + left_ * scale_;
        const double rx = r.left() + (image_.width() - right_) * scale_;
        const double ty = r.top() + top_ * scale_;
        const double by = r.top() + (image_.height() - bottom_) * scale_;

        Guide best = Guide::None;
        double bestDistance = tolerance + 1.0;
        auto consider = [&](Guide guide, double distance) {
            if (distance <= tolerance && distance < bestDistance) {
                best = guide;
                bestDistance = distance;
            }
        };
        if (pos.y() >= r.top() - tolerance && pos.y() <= r.bottom() + tolerance) {
            consider(Guide::Left, std::abs(pos.x() - lx));
            consider(Guide::Right, std::abs(pos.x() - rx));
        }
        if (pos.x() >= r.left() - tolerance && pos.x() <= r.right() + tolerance) {
            consider(Guide::Top, std::abs(pos.y() - ty));
            consider(Guide::Bottom, std::abs(pos.y() - by));
        }
        return best;
    }

    void applyDrag(const QPointF& pos) {
        if (image_.isNull() || scale_ <= 0.0) return;
        const QRectF r = imageRect();
        const int w = image_.width();
        const int h = image_.height();
        const int ix = static_cast<int>(std::lround((pos.x() - r.left()) / scale_));
        const int iy = static_cast<int>(std::lround((pos.y() - r.top()) / scale_));

        int left = left_;
        int right = right_;
        int top = top_;
        int bottom = bottom_;
        switch (dragging_) {
        case Guide::Left:
            left = std::clamp(ix, 0, w - right_);
            break;
        case Guide::Right:
            right = std::clamp(w - ix, 0, w - left_);
            break;
        case Guide::Top:
            top = std::clamp(iy, 0, h - bottom_);
            break;
        case Guide::Bottom:
            bottom = std::clamp(h - iy, 0, h - top_);
            break;
        case Guide::None:
            return;
        }
        if (left == left_ && right == right_ && top == top_ && bottom == bottom_) return;
        left_ = left;
        right_ = right;
        top_ = top;
        bottom_ = bottom;
        update();
        if (edgesChanged) edgesChanged(left_, right_, top_, bottom_);
    }

    QImage image_;
    double scale_ = 1.0;
    bool customZoom_ = false;
    bool panning_ = false;
    bool spaceHeld_ = false;
    QPointF offset_;
    QPointF lastPos_;
    QPoint hoverPixel_{-1, -1};
    int left_ = 0;
    int right_ = 0;
    int top_ = 0;
    int bottom_ = 0;
    Guide dragging_ = Guide::None;
};

// ---------------------------------------------------------------------------
// Live stretch preview at the node's current size (or a user-tweaked size).
// ---------------------------------------------------------------------------
class Scale9EditorDialog::Preview : public QWidget {
public:
    explicit Preview(const QImage& image, QWidget* parent = nullptr)
        : QWidget(parent), image_(image) {
        setMinimumSize(240, 240);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }

    void setState(bool enabled, int left, int right, int top, int bottom,
                  const QSizeF& target) {
        enabled_ = enabled;
        left_ = left;
        right_ = right;
        top_ = top;
        bottom_ = bottom;
        target_ = target;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), QColor(QStringLiteral("#17181c")));
        if (image_.isNull() || target_.width() <= 0.0 || target_.height() <= 0.0) return;

        const QRectF area = QRectF(rect()).adjusted(14.0, 14.0, -14.0, -14.0);
        if (area.width() <= 1.0 || area.height() <= 1.0) return;
        const double fit = std::min(area.width() / target_.width(),
                                    area.height() / target_.height());
        const QSizeF shown(target_.width() * fit, target_.height() * fit);
        const QRectF dest(area.center().x() - shown.width() / 2.0,
                          area.center().y() - shown.height() / 2.0,
                          shown.width(), shown.height());

        drawCheckerboard(p, dest);
        p.save();
        p.translate(dest.topLeft());
        p.scale(fit, fit);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        drawNinePatch(p, image_, QRectF(0.0, 0.0, target_.width(), target_.height()),
                      left_, right_, top_, bottom_, enabled_);
        p.restore();

        p.setPen(QPen(QColor(QStringLiteral("#4a4d57")), 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawRect(dest);
    }

private:
    QImage image_;
    bool enabled_ = true;
    int left_ = 0;
    int right_ = 0;
    int top_ = 0;
    int bottom_ = 0;
    QSizeF target_;
};

// ---------------------------------------------------------------------------
// Dialog
// ---------------------------------------------------------------------------
Scale9EditorDialog::Scale9EditorDialog(const QImage& image,
                                       bool enabled,
                                       int left,
                                       int right,
                                       int top,
                                       int bottom,
                                       const QSizeF& previewSize,
                                       const QString& resourceLabel,
                                       QWidget* parent)
    : QDialog(parent),
      image_(image),
      enabled_(enabled),
      left_(left),
      right_(right),
      top_(top),
      bottom_(bottom),
      previewSize_(previewSize) {
    setWindowTitle(resourceLabel.isEmpty()
                       ? QStringLiteral("九宫格编辑器")
                       : QStringLiteral("九宫格编辑器 — %1").arg(resourceLabel));
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setMinimumSize(840, 580);
    resize(1040, 690);

    const int imageW = std::max(1, image_.width());
    const int imageH = std::max(1, image_.height());
    if (previewSize_.width() <= 0.0 || previewSize_.height() <= 0.0) {
        previewSize_ = QSizeF(imageW, imageH);
    }

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    auto* header = new QHBoxLayout();
    infoLabel_ = new QLabel(this);
    infoLabel_->setStyleSheet(QStringLiteral("color: #8b919d;"));
    header->addWidget(infoLabel_, 1);

    enableCheck_ = new QCheckBox(QStringLiteral("启用九宫格拉伸 (Scale9Enable)"), this);
    enableCheck_->setObjectName(QStringLiteral("s9-enable"));
    enableCheck_->setChecked(enabled_);
    header->addWidget(enableCheck_);
    root->addLayout(header);

    auto* body = new QHBoxLayout();
    body->setSpacing(10);

    auto* sourceGroup =
        new QGroupBox(QStringLiteral("源图 · 拖动橙色参考线，滚轮缩放，空格/中键平移"), this);
    auto* sourceLayout = new QVBoxLayout(sourceGroup);

    auto* zoomRow = new QHBoxLayout();
    zoomRow->setSpacing(4);
    auto* fitButton = new QPushButton(QStringLiteral("适应窗口"), sourceGroup);
    auto* actualButton = new QPushButton(QStringLiteral("100%"), sourceGroup);
    auto* zoomOutButton = new QPushButton(QStringLiteral("－"), sourceGroup);
    auto* zoomInButton = new QPushButton(QStringLiteral("＋"), sourceGroup);
    zoomOutButton->setFixedWidth(32);
    zoomInButton->setFixedWidth(32);
    zoomRow->addWidget(fitButton);
    zoomRow->addWidget(actualButton);
    zoomRow->addStretch(1);
    zoomRow->addWidget(zoomOutButton);
    zoomRow->addWidget(zoomInButton);
    sourceLayout->addLayout(zoomRow);

    canvas_ = new Canvas(image_, sourceGroup);
    sourceLayout->addWidget(canvas_);
    connect(fitButton, &QPushButton::clicked, this, [this]() { canvas_->resetView(); });
    connect(actualButton, &QPushButton::clicked, this, [this]() { canvas_->setZoom(1.0); });
    connect(zoomOutButton, &QPushButton::clicked, this,
            [this]() { canvas_->stepZoom(1.0 / 1.5); });
    connect(zoomInButton, &QPushButton::clicked, this,
            [this]() { canvas_->stepZoom(1.5); });
    body->addWidget(sourceGroup, 3);

    auto* previewGroup = new QGroupBox(QStringLiteral("拉伸预览"), this);
    auto* previewLayout = new QVBoxLayout(previewGroup);
    preview_ = new Preview(image_, previewGroup);
    previewLayout->addWidget(preview_, 1);

    auto* sizeRow = new QHBoxLayout();
    sizeRow->setSpacing(6);
    sizeRow->addWidget(new QLabel(QStringLiteral("宽"), previewGroup));
    previewWidthSpin_ = new QSpinBox(previewGroup);
    previewWidthSpin_->setObjectName(QStringLiteral("s9-preview-width"));
    previewWidthSpin_->setRange(1, 8192);
    previewWidthSpin_->setValue(std::max(1, static_cast<int>(std::lround(previewSize_.width()))));
    previewWidthSpin_->setKeyboardTracking(false);
    sizeRow->addWidget(previewWidthSpin_, 1);
    sizeRow->addWidget(new QLabel(QStringLiteral("高"), previewGroup));
    previewHeightSpin_ = new QSpinBox(previewGroup);
    previewHeightSpin_->setObjectName(QStringLiteral("s9-preview-height"));
    previewHeightSpin_->setRange(1, 8192);
    previewHeightSpin_->setValue(std::max(1, static_cast<int>(std::lround(previewSize_.height()))));
    previewHeightSpin_->setKeyboardTracking(false);
    sizeRow->addWidget(previewHeightSpin_, 1);
    previewLayout->addLayout(sizeRow);
    body->addWidget(previewGroup, 2);
    root->addLayout(body, 1);

    auto* edgeGroup = new QGroupBox(QStringLiteral("边距 (px)"), this);
    auto* edgeRow = new QHBoxLayout(edgeGroup);
    edgeRow->setSpacing(8);
    auto makeEdge = [&](const QString& label, QSpinBox*& spin, int value, int maximum,
                        const QString& objectName) {
        edgeRow->addWidget(new QLabel(label, edgeGroup));
        spin = new QSpinBox(edgeGroup);
        spin->setObjectName(objectName);
        spin->setRange(0, maximum);
        spin->setValue(std::clamp(value, 0, maximum));
        spin->setKeyboardTracking(false);
        spin->setSuffix(QStringLiteral(" px"));
        spin->setMinimumWidth(84);
        edgeRow->addWidget(spin, 1);
    };
    makeEdge(QStringLiteral("左 L"), leftSpin_, left_, imageW, QStringLiteral("s9-left"));
    makeEdge(QStringLiteral("右 R"), rightSpin_, right_, imageW, QStringLiteral("s9-right"));
    makeEdge(QStringLiteral("上 T"), topSpin_, top_, imageH, QStringLiteral("s9-top"));
    makeEdge(QStringLiteral("下 B"), bottomSpin_, bottom_, imageH, QStringLiteral("s9-bottom"));
    root->addWidget(edgeGroup);

    auto* hint = new QLabel(
        QStringLiteral("提示：拖动参考线可逐像素调整；双击源图重置缩放。中心区域由源图尺寸减去四条边距得出。"),
        this);
    hint->setStyleSheet(QStringLiteral("color: #757b86; font-size: 11px;"));
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    auto* resetButton =
        buttons->addButton(QStringLiteral("重置边距"), QDialogButtonBox::ResetRole);
    connect(resetButton, &QPushButton::clicked, this, [this]() { setEdges(0, 0, 0, 0); });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    canvas_->edgesChanged = [this](int l, int r, int t, int b) {
        applyEdges(l, r, t, b);
    };

    connect(leftSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int) { applyEdges(leftSpin_->value(), right_, top_, bottom_); });
    connect(rightSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int) { applyEdges(left_, rightSpin_->value(), top_, bottom_); });
    connect(topSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int) { applyEdges(left_, right_, topSpin_->value(), bottom_); });
    connect(bottomSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int) { applyEdges(left_, right_, top_, bottomSpin_->value()); });

    connect(enableCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        enabled_ = checked;
        syncControls();
    });

    connect(previewWidthSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int value) {
                previewSize_.setWidth(value);
                syncControls();
            });
    connect(previewHeightSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int value) {
                previewSize_.setHeight(value);
                syncControls();
            });

    applyEdges(left_, right_, top_, bottom_);
}

bool Scale9EditorDialog::scale9Enabled() const { return enabled_; }
int Scale9EditorDialog::leftEdge() const { return left_; }
int Scale9EditorDialog::rightEdge() const { return right_; }
int Scale9EditorDialog::topEdge() const { return top_; }
int Scale9EditorDialog::bottomEdge() const { return bottom_; }

void Scale9EditorDialog::setScale9Enabled(bool enabled) {
    enabled_ = enabled;
    syncControls();
}

void Scale9EditorDialog::setEdges(int left, int right, int top, int bottom) {
    applyEdges(left, right, top, bottom);
}

void Scale9EditorDialog::setPreviewSize(const QSizeF& size) {
    if (size.width() > 0.0 && size.height() > 0.0) previewSize_ = size;
    syncControls();
}

void Scale9EditorDialog::applyEdges(int left, int right, int top, int bottom) {
    const int w = image_.isNull() ? 4096 : image_.width();
    const int h = image_.isNull() ? 4096 : image_.height();
    int l = std::clamp(left, 0, w);
    int r = std::clamp(right, 0, w);
    int t = std::clamp(top, 0, h);
    int b = std::clamp(bottom, 0, h);
    if (l + r > w) r = std::max(0, w - l);
    if (t + b > h) b = std::max(0, h - t);

    if (l == left_ && r == right_ && t == top_ && b == bottom_) {
        syncControls();
        return;
    }
    left_ = l;
    right_ = r;
    top_ = t;
    bottom_ = b;
    syncControls();
}

void Scale9EditorDialog::updateInfoLabel() {
    if (!infoLabel_) return;
    infoLabel_->setText(
        QStringLiteral("源图 %1 × %2 px    ·    边距 L %3  R %4  T %5  B %6    ·    预览 %7 × %8 px")
            .arg(image_.width())
            .arg(image_.height())
            .arg(left_)
            .arg(right_)
            .arg(top_)
            .arg(bottom_)
            .arg(previewSize_.width(), 0, 'f', 0)
            .arg(previewSize_.height(), 0, 'f', 0));
}

void Scale9EditorDialog::syncControls() {
    if (leftSpin_) {
        const QSignalBlocker bl(leftSpin_);
        const QSignalBlocker br(rightSpin_);
        const QSignalBlocker bt(topSpin_);
        const QSignalBlocker bb(bottomSpin_);
        leftSpin_->setValue(left_);
        rightSpin_->setValue(right_);
        topSpin_->setValue(top_);
        bottomSpin_->setValue(bottom_);
    }
    if (enableCheck_) {
        const QSignalBlocker blocker(enableCheck_);
        enableCheck_->setChecked(enabled_);
    }
    if (previewWidthSpin_) {
        const QSignalBlocker bw(previewWidthSpin_);
        const QSignalBlocker bh(previewHeightSpin_);
        previewWidthSpin_->setValue(
            std::max(1, static_cast<int>(std::lround(previewSize_.width()))));
        previewHeightSpin_->setValue(
            std::max(1, static_cast<int>(std::lround(previewSize_.height()))));
    }
    if (canvas_) canvas_->setEdges(left_, right_, top_, bottom_);
    if (preview_) {
        preview_->setState(enabled_, left_, right_, top_, bottom_, previewSize_);
    }
    updateInfoLabel();
}

} // namespace csdstudio::app
