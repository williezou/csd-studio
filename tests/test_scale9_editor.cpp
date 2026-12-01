#include "app/Scale9EditorDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QSpinBox>
#include <cstdio>

using namespace csdstudio::app;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::fprintf(stderr, "CHECK failed at %s:%d: %s\n", __FILE__, __LINE__,   \
                         #cond);                                                       \
            return 1;                                                                  \
        }                                                                              \
    } while (0)

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    QImage image(40, 24, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(236, 238, 244, 255));
    {
        QPainter painter(&image);
        painter.fillRect(QRect(0, 0, 40, 3), QColor(220, 76, 76));
        painter.fillRect(QRect(0, 21, 40, 3), QColor(72, 132, 214));
        painter.fillRect(QRect(0, 0, 5, 24), QColor(72, 190, 120));
        painter.fillRect(QRect(35, 0, 5, 24), QColor(240, 172, 48));
        painter.setPen(QPen(QColor(90, 94, 104), 1));
        painter.drawLine(0, 12, 40, 12);
    }

    Scale9EditorDialog dialog(image, true, 4, 6, 3, 5, QSizeF(120, 80),
                              QStringLiteral("ui/frame.png"));
    CHECK(dialog.scale9Enabled());
    CHECK(dialog.leftEdge() == 4);
    CHECK(dialog.rightEdge() == 6);
    CHECK(dialog.topEdge() == 3);
    CHECK(dialog.bottomEdge() == 5);

    auto* leftSpin = dialog.findChild<QSpinBox*>(QStringLiteral("s9-left"));
    auto* rightSpin = dialog.findChild<QSpinBox*>(QStringLiteral("s9-right"));
    auto* topSpin = dialog.findChild<QSpinBox*>(QStringLiteral("s9-top"));
    auto* bottomSpin = dialog.findChild<QSpinBox*>(QStringLiteral("s9-bottom"));
    auto* previewWidthSpin =
        dialog.findChild<QSpinBox*>(QStringLiteral("s9-preview-width"));
    auto* previewHeightSpin =
        dialog.findChild<QSpinBox*>(QStringLiteral("s9-preview-height"));
    auto* enableCheck = dialog.findChild<QCheckBox*>(QStringLiteral("s9-enable"));
    CHECK(leftSpin && rightSpin && topSpin && bottomSpin);
    CHECK(previewWidthSpin && previewHeightSpin && enableCheck);
    CHECK(leftSpin->value() == 4);
    CHECK(rightSpin->value() == 6);
    CHECK(topSpin->value() == 3);
    CHECK(bottomSpin->value() == 5);
    CHECK(previewWidthSpin->value() == 120);
    CHECK(previewHeightSpin->value() == 80);
    CHECK(enableCheck->isChecked());

    // Editing a spin box drives the dialog state synchronously.
    leftSpin->setValue(7);
    CHECK(dialog.leftEdge() == 7);
    CHECK(leftSpin->value() == 7);

    // Opposite edges cannot overlap: the later value is clamped.
    dialog.setEdges(30, 20, 0, 0);
    CHECK(dialog.leftEdge() == 30);
    CHECK(dialog.rightEdge() == 10);
    dialog.setEdges(0, 0, 30, 20);
    CHECK(dialog.topEdge() == 24);
    CHECK(dialog.bottomEdge() == 0);

    dialog.setPreviewSize(QSizeF(220, 60));
    CHECK(previewWidthSpin->value() == 220);
    CHECK(previewHeightSpin->value() == 60);

    dialog.setScale9Enabled(false);
    CHECK(!dialog.scale9Enabled());
    CHECK(!enableCheck->isChecked());
    enableCheck->setChecked(true);
    CHECK(dialog.scale9Enabled());

    // The custom canvases must render without a real display.
    dialog.setEdges(5, 6, 3, 4);
    dialog.setPreviewSize(QSizeF(200, 80));
    dialog.show();
    QApplication::processEvents();
    const QPixmap shot = dialog.grab();
    CHECK(!shot.isNull());
    CHECK(shot.width() > 200);
    const QString shotPath = qEnvironmentVariable("CSDSTUDIO_SCALE9_SHOT");
    if (!shotPath.isEmpty()) shot.save(shotPath);
    dialog.close();

    // No image: the dialog still opens in a usable state for inspecting values.
    Scale9EditorDialog emptyDialog(QImage(), false, 0, 0, 0, 0, QSizeF(32, 32));
    CHECK(!emptyDialog.scale9Enabled());
    CHECK(emptyDialog.leftEdge() == 0);
    emptyDialog.setEdges(10, 10, 10, 10);
    CHECK(emptyDialog.leftEdge() == 10);

    std::printf("test_scale9_editor passed\n");
    return 0;
}
