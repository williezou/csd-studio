#pragma once

#include <QWidget>
#include <vector>

#include "core/scene/SceneModel.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTimer;

namespace csdstudio::app {

class EditorDocument;
class TimelineStrip;

// Read-only Timeline preview for the active document: seek / play the CSD's
// <Animation> block and drive the canvas without touching the document bytes.
class TimelinePanel : public QWidget {
    Q_OBJECT

public:
    explicit TimelinePanel(QWidget* parent = nullptr);

    void setDocument(EditorDocument* doc);
    // Re-reads the document's animation block (after undo / external edits).
    void refresh();
    void stopPlayback();

signals:
    void previewFrameRequested(int frame);
    void previewCleared();

private:
    const csdstudio::core::AnimationData& animation() const;
    void applyClipRange();
    void rebuildKeyFrames();
    void showFrame(int frame, bool notify);
    void togglePlayback();
    void jumpKeyframe(int direction);
    void exitPreview();
    void updateControls();
    void onTick();
    int currentFrame() const;

    EditorDocument* doc_ = nullptr;

    QComboBox* clipCombo_ = nullptr;
    QPushButton* playButton_ = nullptr;
    QPushButton* prevKeyButton_ = nullptr;
    QPushButton* nextKeyButton_ = nullptr;
    QPushButton* exitButton_ = nullptr;
    QSpinBox* frameSpin_ = nullptr;
    QLabel* totalLabel_ = nullptr;
    QLabel* infoLabel_ = nullptr;
    QCheckBox* loopCheck_ = nullptr;
    TimelineStrip* strip_ = nullptr;
    QTimer* timer_ = nullptr;

    std::vector<int> keyFrames_;
    int rangeStart_ = 0;
    int rangeEnd_ = 0;
    double playFrame_ = 0.0;
    bool previewActive_ = false;
    bool updating_ = false;
};

} // namespace csdstudio::app
