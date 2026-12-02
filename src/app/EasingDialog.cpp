#include "app/EasingDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>

#include <algorithm>

namespace csdstudio::app {

namespace {

struct Preset {
    int type;
    const char* name;
};

const Preset kPresets[] = {
    {-1, "自定义贝塞尔 (Custom)"},
    {0, "线性 (Linear)"},
    {1, "正弦缓入 (Sine In)"},
    {2, "正弦缓出 (Sine Out)"},
    {3, "正弦缓入缓出 (Sine InOut)"},
    {4, "二次方缓入 (Quad In)"},
    {5, "二次方缓出 (Quad Out)"},
    {6, "二次方缓入缓出 (Quad InOut)"},
    {7, "三次方缓入 (Cubic In)"},
    {8, "三次方缓出 (Cubic Out)"},
    {9, "三次方缓入缓出 (Cubic InOut)"},
    {10, "四次方缓入 (Quart In)"},
    {11, "四次方缓出 (Quart Out)"},
    {12, "四次方缓入缓出 (Quart InOut)"},
    {13, "五次方缓入 (Quint In)"},
    {14, "五次方缓出 (Quint Out)"},
    {15, "五次方缓入缓出 (Quint InOut)"},
    {16, "指数缓入 (Expo In)"},
    {17, "指数缓出 (Expo Out)"},
    {18, "指数缓入缓出 (Expo InOut)"},
    {19, "圆形缓入 (Circ In)"},
    {20, "圆形缓出 (Circ Out)"},
    {21, "圆形缓入缓出 (Circ InOut)"},
    {22, "弹性缓入 (Elastic In)"},
    {23, "弹性缓出 (Elastic Out)"},
    {24, "弹性缓入缓出 (Elastic InOut)"},
    {25, "回弹缓入 (Back In)"},
    {26, "回弹缓出 (Back Out)"},
    {27, "回弹缓入缓出 (Back InOut)"},
    {28, "反弹缓入 (Bounce In)"},
    {29, "反弹缓出 (Bounce Out)"},
    {30, "反弹缓入缓出 (Bounce InOut)"},
};

const std::vector<csdstudio::core::Vec2f>& defaultPoints() {
    static const std::vector<csdstudio::core::Vec2f> kDefaults = {
        {0.0f, 0.0f}, {0.3333f, 0.0f}, {0.6667f, 1.0f}, {1.0f, 1.0f}};
    return kDefaults;
}

} // namespace

// Lightweight curve preview; no Q_OBJECT needed because it exposes no signals.
class CurvePreview : public QWidget {
public:
    explicit CurvePreview(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumHeight(140);
    }

    void setCurve(const csdstudio::core::AnimEasing& easing) {
        easing_ = easing;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRectF r = rect().adjusted(10, 10, -10, -10);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(32, 34, 40));
        p.drawRoundedRect(r, 4, 4);

        // Keep some headroom for overshooting curves (Back / Elastic).
        constexpr double yMin = -0.25;
        constexpr double yMax = 1.25;
        auto mapPoint = [&](double x, double y) {
            return QPointF(r.left() + x * r.width(),
                           r.bottom() - ((y - yMin) / (yMax - yMin)) * r.height());
        };

        p.setPen(QPen(QColor(58, 62, 70), 1.0));
        p.drawLine(mapPoint(0.0, 0.0), mapPoint(1.0, 0.0));
        p.drawLine(mapPoint(0.0, 1.0), mapPoint(1.0, 1.0));
        for (int i = 1; i < 4; ++i) {
            const double x = i / 4.0;
            p.setPen(QPen(QColor(48, 51, 58), 1.0, Qt::DotLine));
            p.drawLine(mapPoint(x, yMin), mapPoint(x, yMax));
        }

        QPainterPath path;
        constexpr int kSamples = 96;
        for (int i = 0; i <= kSamples; ++i) {
            const double t = double(i) / kSamples;
            const double v = csdstudio::core::evaluateEasing(easing_, float(t));
            const QPointF pt = mapPoint(t, v);
            if (i == 0) {
                path.moveTo(pt);
            } else {
                path.lineTo(pt);
            }
        }
        p.setPen(QPen(QColor(116, 170, 240), 2.0));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);

        p.setBrush(QColor(240, 162, 62));
        p.setPen(Qt::NoPen);
        p.drawEllipse(mapPoint(0.0, 0.0), 3.0, 3.0);
        p.drawEllipse(mapPoint(1.0, 1.0), 3.0, 3.0);
    }

private:
    csdstudio::core::AnimEasing easing_;
};

EasingDialog::EasingDialog(int easingType,
                           const std::vector<csdstudio::core::Vec2f>& points,
                           bool tween,
                           QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(QStringLiteral("编辑运动曲线"));

    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(8);

    tweenCheck_ = new QCheckBox(QStringLiteral("启用补间 (Tween)"), this);
    tweenCheck_->setChecked(tween);
    layout->addWidget(tweenCheck_);

    auto* presetRow = new QHBoxLayout;
    presetRow->addWidget(new QLabel(QStringLiteral("曲线预设："), this));
    presetCombo_ = new QComboBox(this);
    for (const auto& preset : kPresets) {
        presetCombo_->addItem(QString::fromUtf8(preset.name), preset.type);
    }
    const int index = presetCombo_->findData(easingType);
    presetCombo_->setCurrentIndex(index >= 0 ? index : 0);
    presetRow->addWidget(presetCombo_, 1);
    layout->addLayout(presetRow);

    customGroup_ = new QWidget(this);
    auto* grid = new QGridLayout(customGroup_);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(6);
    grid->addWidget(new QLabel(QStringLiteral("控制点"), customGroup_), 0, 0);
    grid->addWidget(new QLabel(QStringLiteral("X"), customGroup_), 0, 1);
    grid->addWidget(new QLabel(QStringLiteral("Y"), customGroup_), 0, 2);

    std::vector<csdstudio::core::Vec2f> pts = points;
    if (pts.size() != 4) pts = defaultPoints();
    for (int i = 0; i < 4; ++i) {
        grid->addWidget(new QLabel(QStringLiteral("P%1").arg(i), customGroup_), i + 1, 0);
        for (int axis = 0; axis < 2; ++axis) {
            auto* spin = new QDoubleSpinBox(customGroup_);
            spin->setRange(-10.0, 10.0);
            spin->setDecimals(4);
            spin->setSingleStep(0.05);
            spin->setValue(axis == 0 ? pts[static_cast<size_t>(i)].x
                                     : pts[static_cast<size_t>(i)].y);
            pointSpins_[i][axis] = spin;
            grid->addWidget(spin, i + 1, axis + 1);
            connect(spin, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
                    [this](double) { updatePreview(); });
        }
    }
    layout->addWidget(customGroup_);

    preview_ = new CurvePreview(this);
    layout->addWidget(preview_, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(presetCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        updateCustomVisibility();
        updatePreview();
    });
    connect(tweenCheck_, &QCheckBox::toggled, this, [this](bool) { updatePreview(); });

    updateCustomVisibility();
    updatePreview();
    resize(440, 380);
}

int EasingDialog::easingType() const {
    return presetCombo_->currentData().toInt();
}

std::vector<csdstudio::core::Vec2f> EasingDialog::points() const {
    std::vector<csdstudio::core::Vec2f> pts;
    pts.reserve(4);
    for (const auto& row : pointSpins_) {
        pts.push_back(csdstudio::core::Vec2f{static_cast<float>(row[0]->value()),
                                             static_cast<float>(row[1]->value())});
    }
    return pts;
}

bool EasingDialog::tween() const {
    return tweenCheck_->isChecked();
}

csdstudio::core::AnimEasing EasingDialog::currentEasing() const {
    csdstudio::core::AnimEasing easing;
    easing.type = easingType();
    if (easing.type == -1) easing.points = points();
    return easing;
}

void EasingDialog::updateCustomVisibility() {
    customGroup_->setVisible(easingType() == -1);
}

void EasingDialog::updatePreview() {
    auto easing = currentEasing();
    if (!tween()) {
        easing.type = 0;
        easing.points.clear();
    }
    preview_->setCurve(easing);
}

} // namespace csdstudio::app
