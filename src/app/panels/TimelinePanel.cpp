#include "app/panels/TimelinePanel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

#include "app/EditorDocument.h"

namespace csdstudio::app {

namespace {
constexpr int kStripHeight = 34;
constexpr int kTickIntervalMs = 16; // ~60 fps preview tick
} // namespace

// Keyframe tick strip with a draggable playhead. Read-only: clicking seeks.
class TimelineStrip : public QWidget {
public:
    explicit TimelineStrip(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumHeight(kStripHeight);
        setMaximumHeight(kStripHeight);
        setCursor(Qt::PointingHandCursor);
    }

    void setRange(int start, int end) {
        rangeStart_ = std::max(0, start);
        rangeEnd_ = std::max(rangeStart_, end);
        update();
    }
    void setFrameValue(int frame) {
        frame_ = frame;
        update();
    }
    void setKeys(std::vector<int> keys) {
        keys_ = std::move(keys);
        update();
    }

    std::function<void(int)> seeked;

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF r = rect().adjusted(6, 4, -6, -4);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(38, 40, 46));
        p.drawRoundedRect(r, 3, 3);

        auto xFor = [&](int frame) {
            const double span = std::max(1, rangeEnd_ - rangeStart_);
            return r.left() + (double(frame - rangeStart_) / span) * r.width();
        };

        p.setPen(QPen(QColor(70, 74, 82), 1.0));
        p.drawLine(QPointF(r.left(), r.center().y()), QPointF(r.right(), r.center().y()));

        p.setPen(QPen(QColor(116, 170, 240), 1.4));
        for (int key : keys_) {
            if (key < rangeStart_ || key > rangeEnd_) continue;
            const double x = xFor(key);
            p.drawLine(QPointF(x, r.top() + 3), QPointF(x, r.bottom() - 3));
        }

        const int shown = std::clamp(frame_, rangeStart_, rangeEnd_);
        const double px = xFor(shown);
        p.setPen(QPen(QColor(240, 162, 62), 1.6));
        p.drawLine(QPointF(px, r.top()), QPointF(px, r.bottom()));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(240, 162, 62));
        p.drawEllipse(QPointF(px, r.top() + 2.0), 3.0, 3.0);
    }

    void mousePressEvent(QMouseEvent* event) override {
        dragging_ = true;
        seekToPoint(event->position());
    }
    void mouseMoveEvent(QMouseEvent* event) override {
        if (dragging_) seekToPoint(event->position());
    }
    void mouseReleaseEvent(QMouseEvent*) override { dragging_ = false; }

private:
    void seekToPoint(QPointF pos) {
        const QRectF r = rect().adjusted(6, 4, -6, -4);
        const double t = std::clamp((pos.x() - r.left()) / std::max(1.0, r.width()), 0.0, 1.0);
        const int frame = rangeStart_ + int(std::lround(t * (rangeEnd_ - rangeStart_)));
        if (seeked) seeked(frame);
    }

    int rangeStart_ = 0;
    int rangeEnd_ = 0;
    int frame_ = 0;
    std::vector<int> keys_;
    bool dragging_ = false;
};

TimelinePanel::TimelinePanel(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);

    auto* row = new QHBoxLayout;
    row->setSpacing(6);

    playButton_ = new QPushButton(QStringLiteral("▶ 播放"), this);
    prevKeyButton_ = new QPushButton(QStringLiteral("◀ 关键帧"), this);
    nextKeyButton_ = new QPushButton(QStringLiteral("关键帧 ▶"), this);
    exitButton_ = new QPushButton(QStringLiteral("退出预览"), this);
    playButton_->setToolTip(QStringLiteral("按动画 Speed 在画布上回放（不修改文档）"));
    prevKeyButton_->setToolTip(QStringLiteral("跳到上一个关键帧"));
    nextKeyButton_->setToolTip(QStringLiteral("跳到下一个关键帧"));
    exitButton_->setToolTip(QStringLiteral("恢复静态显示并回到起始帧"));
    const char* ghostStyle = "QPushButton{padding:3px 8px;}";
    playButton_->setStyleSheet(ghostStyle);
    prevKeyButton_->setStyleSheet(ghostStyle);
    nextKeyButton_->setStyleSheet(ghostStyle);
    exitButton_->setStyleSheet(ghostStyle);

    clipCombo_ = new QComboBox(this);
    clipCombo_->setMinimumWidth(150);
    clipCombo_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    clipCombo_->setToolTip(QStringLiteral("动画区间：<AnimationList> 中命名的片段"));

    frameSpin_ = new QSpinBox(this);
    frameSpin_->setRange(0, 0);
    frameSpin_->setToolTip(QStringLiteral("当前帧"));
    totalLabel_ = new QLabel(QStringLiteral("/ 0"), this);
    totalLabel_->setStyleSheet(QStringLiteral("color:#8b919d;"));

    loopCheck_ = new QCheckBox(QStringLiteral("循环"), this);
    loopCheck_->setChecked(true);

    row->addWidget(clipCombo_);
    row->addWidget(playButton_);
    row->addWidget(prevKeyButton_);
    row->addWidget(nextKeyButton_);
    row->addSpacing(4);
    row->addWidget(frameSpin_);
    row->addWidget(totalLabel_);
    row->addWidget(loopCheck_);
    row->addStretch(1);
    row->addWidget(exitButton_);
    layout->addLayout(row);

    strip_ = new TimelineStrip(this);
    strip_->seeked = [this](int frame) {
        playFrame_ = frame;
        showFrame(frame, true);
    };
    layout->addWidget(strip_);

    infoLabel_ = new QLabel(this);
    infoLabel_->setStyleSheet(QStringLiteral("color:#8b919d;font-size:11px;"));
    infoLabel_->setWordWrap(true);
    layout->addWidget(infoLabel_);

    timer_ = new QTimer(this);
    timer_->setInterval(kTickIntervalMs);
    connect(timer_, &QTimer::timeout, this, &TimelinePanel::onTick);

    connect(playButton_, &QPushButton::clicked, this, &TimelinePanel::togglePlayback);
    connect(prevKeyButton_, &QPushButton::clicked, this, [this] { jumpKeyframe(-1); });
    connect(nextKeyButton_, &QPushButton::clicked, this, [this] { jumpKeyframe(1); });
    connect(exitButton_, &QPushButton::clicked, this, &TimelinePanel::exitPreview);
    connect(frameSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int frame) {
        if (updating_) return;
        playFrame_ = frame;
        showFrame(frame, true);
    });
    connect(clipCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        if (updating_) return;
        applyClipRange();
        rebuildKeyFrames();
        playFrame_ = rangeStart_;
        showFrame(rangeStart_, previewActive_);
        updateControls();
    });

    updateControls();
}

const core::AnimationData& TimelinePanel::animation() const {
    static const core::AnimationData kEmpty;
    return doc_ ? doc_->session().animation() : kEmpty;
}

void TimelinePanel::setDocument(EditorDocument* doc) {
    if (doc == doc_) {
        refresh();
        if (previewActive_) emit previewFrameRequested(currentFrame());
        return;
    }
    stopPlayback();
    const bool wasPreviewing = previewActive_;
    previewActive_ = false;
    playFrame_ = 0.0;
    doc_ = doc;
    refresh();
    if (wasPreviewing) emit previewCleared();
}

void TimelinePanel::refresh() {
    updating_ = true;

    const auto& anim = animation();
    clipCombo_->clear();

    clipCombo_->addItem(QStringLiteral("全部动画 (0 - %1)").arg(std::max(0, anim.duration)),
                        QPoint(0, std::max(0, anim.duration)));

    int activeIndex = 0;
    for (int i = 0; i < int(anim.clips.size()); ++i) {
        const auto& clip = anim.clips[i];
        clipCombo_->addItem(QStringLiteral("%1 (%2 - %3)")
                                .arg(QString::fromStdString(clip.name))
                                .arg(clip.startIndex)
                                .arg(clip.endIndex),
                            QPoint(clip.startIndex, clip.endIndex));
        if (!anim.activeName.empty() && clip.name == anim.activeName) activeIndex = i + 1;
    }
    clipCombo_->setCurrentIndex(activeIndex);

    applyClipRange();
    rebuildKeyFrames();
    if (!anim.present) playFrame_ = 0.0;
    showFrame(int(std::lround(playFrame_)), false);

    updating_ = false;
    updateControls();
}

void TimelinePanel::applyClipRange() {
    const QPoint range = clipCombo_->currentData().toPoint();
    const int start = std::max(0, range.x());
    const int end = std::max(start, range.y());
    rangeStart_ = start;
    rangeEnd_ = end;
    strip_->setRange(start, end);
    frameSpin_->setRange(start, end);
    playFrame_ = std::clamp(playFrame_, double(start), double(end));
}

void TimelinePanel::rebuildKeyFrames() {
    keyFrames_.clear();
    const auto& anim = animation();
    if (anim.present) {
        for (int key : anim.keyFrames()) {
            if (key >= rangeStart_ && key <= rangeEnd_) keyFrames_.push_back(key);
        }
    }
    strip_->setKeys(keyFrames_);
}

void TimelinePanel::showFrame(int frame, bool notify) {
    const int clamped = std::clamp(frame, rangeStart_, rangeEnd_);
    updating_ = true;
    frameSpin_->setValue(clamped);
    updating_ = false;
    strip_->setFrameValue(clamped);
    if (notify && animation().present) {
        previewActive_ = true;
        emit previewFrameRequested(clamped);
    }
    updateControls();
}

int TimelinePanel::currentFrame() const {
    return std::clamp(int(std::lround(playFrame_)), rangeStart_, rangeEnd_);
}

void TimelinePanel::togglePlayback() {
    if (!animation().present) return;
    if (timer_->isActive()) {
        stopPlayback();
        return;
    }
    if (playFrame_ >= rangeEnd_) playFrame_ = rangeStart_;
    previewActive_ = true;
    showFrame(currentFrame(), true);
    timer_->start();
    updateControls();
}

void TimelinePanel::stopPlayback() {
    if (timer_) timer_->stop();
    updateControls();
}

void TimelinePanel::jumpKeyframe(int direction) {
    if (!animation().present) return;
    const int cur = currentFrame();
    int target = direction > 0 ? rangeEnd_ : rangeStart_;
    if (direction > 0) {
        for (int key : keyFrames_) {
            if (key > cur) {
                target = key;
                break;
            }
        }
    } else {
        for (auto it = keyFrames_.rbegin(); it != keyFrames_.rend(); ++it) {
            if (*it < cur) {
                target = *it;
                break;
            }
        }
    }
    stopPlayback();
    playFrame_ = target;
    showFrame(target, true);
}

void TimelinePanel::exitPreview() {
    stopPlayback();
    const bool wasPreviewing = previewActive_;
    previewActive_ = false;
    playFrame_ = rangeStart_;
    showFrame(rangeStart_, false);
    if (wasPreviewing) emit previewCleared();
}

void TimelinePanel::onTick() {
    const auto& anim = animation();
    if (!anim.present) {
        stopPlayback();
        return;
    }
    const double speed = anim.speed > 0.01f ? anim.speed : 1.0f;
    // One preview tick = one editor frame at 60 fps, scaled by the CSD Speed.
    playFrame_ += speed * (timer_->interval() / 16.0);
    if (playFrame_ > rangeEnd_) {
        if (loopCheck_->isChecked()) {
            playFrame_ = rangeStart_;
        } else {
            playFrame_ = rangeEnd_;
            stopPlayback();
        }
    }
    showFrame(int(std::lround(playFrame_)), true);
}

void TimelinePanel::updateControls() {
    const auto& anim = animation();
    const bool playable = anim.present && !anim.tracks.empty();
    const bool hasKeys = playable && !keyFrames_.empty();

    playButton_->setText(timer_->isActive() ? QStringLiteral("⏸ 暂停")
                                            : QStringLiteral("▶ 播放"));
    playButton_->setEnabled(playable);
    prevKeyButton_->setEnabled(hasKeys);
    nextKeyButton_->setEnabled(hasKeys);
    exitButton_->setEnabled(previewActive_ || timer_->isActive());
    frameSpin_->setEnabled(playable);
    clipCombo_->setEnabled(anim.present);
    loopCheck_->setEnabled(playable);
    totalLabel_->setText(QStringLiteral("/ %1").arg(rangeEnd_));

    if (!anim.present) {
        infoLabel_->setText(QStringLiteral("当前文档没有 <Animation> 动画块。"));
    } else if (anim.tracks.empty()) {
        infoLabel_->setText(QStringLiteral("动画块为空：没有 <Timeline> 轨道。"));
    } else {
        infoLabel_->setText(QStringLiteral("%1 条轨道 · %2 个关键帧 · Duration %3 帧 · Speed ×%4%5")
                                .arg(anim.tracks.size())
                                .arg(anim.keyFrames().size())
                                .arg(anim.duration)
                                .arg(anim.speed, 0, 'f', 2)
                                .arg(previewActive_ ? QStringLiteral(" · 正在预览")
                                                    : QString()));
    }
}

} // namespace csdstudio::app
