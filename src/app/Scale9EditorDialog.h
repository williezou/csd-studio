#pragma once

#include <QDialog>
#include <QImage>
#include <QSizeF>
#include <QString>

class QCheckBox;
class QLabel;
class QSpinBox;

namespace csdstudio::app {

// Pixel-accurate nine-slice editor for ImageView / Button / Panel / ScrollView /
// ListView / PageView. The source texture is shown at an arbitrary zoom with four
// draggable inset guides; a live stretch preview uses the node's current size.
class Scale9EditorDialog : public QDialog {
    Q_OBJECT

public:
    Scale9EditorDialog(const QImage& image,
                       bool enabled,
                       int left,
                       int right,
                       int top,
                       int bottom,
                       const QSizeF& previewSize,
                       const QString& resourceLabel = QString(),
                       QWidget* parent = nullptr);

    bool scale9Enabled() const;
    int leftEdge() const;
    int rightEdge() const;
    int topEdge() const;
    int bottomEdge() const;

    // Programmatic editing hooks (tests / smoke automation).
    void setScale9Enabled(bool enabled);
    void setEdges(int left, int right, int top, int bottom);
    void setPreviewSize(const QSizeF& size);

private:
    class Canvas;
    class Preview;

    void applyEdges(int left, int right, int top, int bottom);
    void syncControls();
    void updateInfoLabel();

    QImage image_;
    bool enabled_ = false;
    int left_ = 0;
    int right_ = 0;
    int top_ = 0;
    int bottom_ = 0;
    QSizeF previewSize_;

    Canvas* canvas_ = nullptr;
    Preview* preview_ = nullptr;
    QLabel* infoLabel_ = nullptr;
    QCheckBox* enableCheck_ = nullptr;
    QSpinBox* leftSpin_ = nullptr;
    QSpinBox* rightSpin_ = nullptr;
    QSpinBox* topSpin_ = nullptr;
    QSpinBox* bottomSpin_ = nullptr;
    QSpinBox* previewWidthSpin_ = nullptr;
    QSpinBox* previewHeightSpin_ = nullptr;
};

} // namespace csdstudio::app
