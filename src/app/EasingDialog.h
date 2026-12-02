#pragma once

#include <QDialog>
#include <vector>

#include "core/scene/SceneModel.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QWidget;

namespace csdstudio::app {

class CurvePreview;

// Motion-curve editor for one key frame: built-in cocos2d-x tween presets or a
// custom cubic bezier (Y control points, matching ActionTimeline semantics).
class EasingDialog : public QDialog {
    Q_OBJECT

public:
    EasingDialog(int easingType,
                 const std::vector<csdstudio::core::Vec2f>& points,
                 bool tween,
                 QWidget* parent = nullptr);

    int easingType() const;
    std::vector<csdstudio::core::Vec2f> points() const;
    bool tween() const;

private:
    void updateCustomVisibility();
    void updatePreview();
    csdstudio::core::AnimEasing currentEasing() const;

    QCheckBox* tweenCheck_ = nullptr;
    QComboBox* presetCombo_ = nullptr;
    QWidget* customGroup_ = nullptr;
    QDoubleSpinBox* pointSpins_[4][2] = {};
    CurvePreview* preview_ = nullptr;
};

} // namespace csdstudio::app
