#pragma once

#include <QDialog>
#include <QString>

class QLabel;

namespace csdstudio::app {

// Large, zoomable image viewer used by the resource tree and atlas editor.
class ImageViewerDialog : public QDialog {
    Q_OBJECT

public:
    explicit ImageViewerDialog(const QString& filePath, QWidget* parent = nullptr);

    QString filePath() const { return filePath_; }
    bool hasImage() const;
    double zoomScale() const;
    void resetView();
    void stepZoom(double factor);

private:
    class Canvas;
    Canvas* canvas_ = nullptr;
    QLabel* zoomLabel_ = nullptr;
    QString filePath_;
};

// Opens a non-modal preview window (caller keeps no ownership).
void showImagePreview(const QString& filePath, QWidget* parent = nullptr);

} // namespace csdstudio::app
