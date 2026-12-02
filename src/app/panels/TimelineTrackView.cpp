#include "app/panels/TimelineTrackView.h"

#include <QContextMenuEvent>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace csdstudio::app {

namespace {

constexpr int kRowHeight = 21;
constexpr int kRulerHeight = 20;
constexpr int kLabelWidth = 232;
constexpr int kLeftPad = 8;
constexpr int kRightPad = 28;
constexpr double kBandThreshold = 4.0;

bool sameKeyRef(const csdstudio::core::AnimKeyRef& a,
                const csdstudio::core::AnimKeyRef& b) {
    return a == b;
}

} // namespace

TimelineTrackView::TimelineTrackView(QWidget* parent) : QWidget(parent) {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    // No widget-wide tooltip here: a multi-line tooltip pops up over the key
    // frames while hovering and hides the bottom-most tracks. The shortcut help
    // lives on the "?" button in the toolbar instead.
}

void TimelineTrackView::setData(std::vector<RowView> rows,
                                int rangeStart,
                                int rangeEnd,
                                int frame,
                                const std::vector<core::AnimKeyRef>& selection) {
    const int newStart = std::max(0, rangeStart);
    const int newEnd = std::max(newStart, rangeEnd);
    const bool rangeChanged = newStart != rangeStart_ || newEnd != rangeEnd_;

    rows_ = std::move(rows);
    rangeStart_ = newStart;
    rangeEnd_ = newEnd;
    if (rangeChanged) {
        viewStart_ = rangeStart_;
        viewEnd_ = rangeEnd_;
    } else {
        clampView();
    }
    frame_ = frame;
    selection_ = selection;
    if (handle_ != Handle::None) {
        handle_ = Handle::None;
        bandActive_ = false;
        dragRefs_.clear();
        dragDelta_ = 0;
    }

    // Folding state is keyed by node, so it survives edits and refreshes; drop
    // tags that no longer exist and reveal any group whose keys got selected
    // programmatically (K, paste, undo...), otherwise they would be invisible.
    bool hasHeader = false;
    for (const RowView& row : rows_) hasHeader = hasHeader || row.groupHeader;
    if (hasHeader) {
        std::vector<long> alive;
        for (long tag : collapsedGroups_) {
            for (const RowView& row : rows_) {
                if (row.actionTag == tag) {
                    alive.push_back(tag);
                    break;
                }
            }
        }
        collapsedGroups_ = std::move(alive);
        for (const core::AnimKeyRef& ref : selection_) {
            setGroupCollapsed(ref.actionTag, false);
        }
    } else {
        collapsedGroups_.clear();
    }

    rebuildVisibleRows();
    updateRowHeight();
    update();
    notifyViewChanged();
}

void TimelineTrackView::rebuildVisibleRows() {
    visibleRows_.clear();
    visibleRows_.reserve(rows_.size());
    for (int i = 0; i < static_cast<int>(rows_.size()); ++i) {
        const RowView& row = rows_[static_cast<size_t>(i)];
        if (row.groupHeader) {
            visibleRows_.push_back(i);
            continue;
        }
        if (isGroupCollapsed(row.actionTag)) continue;
        visibleRows_.push_back(i);
    }
}

void TimelineTrackView::updateRowHeight() {
    setMinimumHeight(kRulerHeight + static_cast<int>(visibleRows_.size()) * kRowHeight + 10);
}

bool TimelineTrackView::isGroupCollapsed(long actionTag) const {
    return std::find(collapsedGroups_.begin(), collapsedGroups_.end(), actionTag) !=
           collapsedGroups_.end();
}

bool TimelineTrackView::isRowVisible(long actionTag, const std::string& property) const {
    const int row = rowIndexFor(actionTag, property);
    return row >= 0 && visiblePosFor(row) >= 0;
}

void TimelineTrackView::setGroupCollapsed(long actionTag, bool collapsed) {
    const bool currently = isGroupCollapsed(actionTag);
    if (currently == collapsed) return;
    if (collapsed) {
        collapsedGroups_.push_back(actionTag);
    } else {
        collapsedGroups_.erase(
            std::remove(collapsedGroups_.begin(), collapsedGroups_.end(), actionTag),
            collapsedGroups_.end());
    }
    rebuildVisibleRows();
    updateRowHeight();

    // Keys hidden by the fold must not stay selected: they would react to
    // Delete / curve edits while being invisible on screen.
    if (collapsed) {
        std::vector<core::AnimKeyRef> visibleSelection;
        for (const core::AnimKeyRef& ref : selection_) {
            if (ref.actionTag != actionTag) visibleSelection.push_back(ref);
        }
        if (visibleSelection.size() != selection_.size()) {
            selection_ = std::move(visibleSelection);
            if (selectionChanged) selectionChanged(selection_);
        }
    }
    update();
}

void TimelineTrackView::toggleAllGroups() {
    bool anyExpanded = false;
    for (const RowView& row : rows_) {
        if (row.groupHeader && !isGroupCollapsed(row.actionTag)) {
            anyExpanded = true;
            break;
        }
    }
    setAllGroupsCollapsed(anyExpanded);
}

void TimelineTrackView::setAllGroupsCollapsed(bool collapsed) {
    collapsedGroups_.clear();
    if (collapsed) {
        for (const RowView& row : rows_) {
            if (row.groupHeader && !isGroupCollapsed(row.actionTag)) {
                collapsedGroups_.push_back(row.actionTag);
            }
        }
    }
    rebuildVisibleRows();
    updateRowHeight();
    if (collapsed) {
        std::vector<core::AnimKeyRef> visibleSelection;
        for (const core::AnimKeyRef& ref : selection_) {
            if (!isGroupCollapsed(ref.actionTag)) visibleSelection.push_back(ref);
        }
        if (visibleSelection.size() != selection_.size()) {
            selection_ = std::move(visibleSelection);
            if (selectionChanged) selectionChanged(selection_);
        }
    }
    update();
}

void TimelineTrackView::setHighlightedNodes(const std::vector<long>& actionTags) {
    if (actionTags == highlightedNodes_) return;
    highlightedNodes_ = actionTags;
    update();
}

bool TimelineTrackView::isNodeHighlighted(long actionTag) const {
    return std::find(highlightedNodes_.begin(), highlightedNodes_.end(), actionTag) !=
           highlightedNodes_.end();
}

bool TimelineTrackView::highlightedRowSpan(int* top, int* bottom) const {
    int first = -1;
    int last = -1;
    long tag = 0;
    for (int pos = 0; pos < static_cast<int>(visibleRows_.size()); ++pos) {
        const RowView& row = rows_[static_cast<size_t>(visibleRows_[static_cast<size_t>(pos)])];
        if (first < 0) {
            if (!isNodeHighlighted(row.actionTag)) continue;
            first = pos;
            tag = row.actionTag;
        } else if (row.actionTag != tag) {
            break;
        }
        last = pos;
    }
    if (first < 0) return false;
    if (top) *top = static_cast<int>(rowTop(first));
    if (bottom) *bottom = static_cast<int>(rowTop(last)) + kRowHeight;
    return true;
}

void TimelineTrackView::resetCollapsedGroups() {
    if (collapsedGroups_.empty()) return;
    collapsedGroups_.clear();
    rebuildVisibleRows();
    updateRowHeight();
    update();
}

void TimelineTrackView::notifyViewChanged() {
    if (viewChanged) viewChanged(zoomFactor());
}

void TimelineTrackView::setCurrentFrame(int frame) {
    frame_ = frame;
    followFrame(frame);
    update();
}

void TimelineTrackView::zoomIn() {
    zoomBy(1.4, timelineRect().center().x());
}

void TimelineTrackView::zoomOut() {
    zoomBy(1.0 / 1.4, timelineRect().center().x());
}

void TimelineTrackView::fitView() {
    viewStart_ = rangeStart_;
    viewEnd_ = rangeEnd_;
    update();
    notifyViewChanged();
}

void TimelineTrackView::setViewStart(int frame) {
    const int span = viewSpan();
    const int clamped = std::clamp(frame, rangeStart_,
                                   std::max(rangeStart_, rangeEnd_ - span));
    if (clamped == viewStart_) return;
    viewStart_ = clamped;
    viewEnd_ = clamped + span;
    update();
    notifyViewChanged();
}

double TimelineTrackView::zoomFactor() const {
    const double span = std::max(1, viewEnd_ - viewStart_);
    const double full = std::max(1, rangeEnd_ - rangeStart_);
    return full / span;
}

QRectF TimelineTrackView::timelineRect() const {
    return QRectF(kLabelWidth + kLeftPad, 0,
                  std::max(1.0, static_cast<double>(width() - kLabelWidth - kLeftPad -
                                                    kRightPad)),
                  static_cast<double>(height()));
}

double TimelineTrackView::xFor(double frame) const {
    const QRectF r = timelineRect();
    const double span = std::max(1, viewEnd_ - viewStart_);
    return r.left() + ((frame - viewStart_) / span) * r.width();
}

double TimelineTrackView::frameAtPrecise(double x) const {
    const QRectF r = timelineRect();
    const double t = std::clamp((x - r.left()) / std::max(1.0, r.width()), 0.0, 1.0);
    return viewStart_ + t * (viewEnd_ - viewStart_);
}

int TimelineTrackView::frameAt(double x) const {
    const QRectF r = timelineRect();
    const double t = std::clamp((x - r.left()) / std::max(1.0, r.width()), 0.0, 1.0);
    return viewStart_ + static_cast<int>(std::lround(t * (viewEnd_ - viewStart_)));
}

int TimelineTrackView::rulerTop() const {
    // Inside a QScrollArea only part of this widget is visible; keep the ruler
    // at the top of that visible part.
    const QRect visible = visibleRegion().boundingRect();
    if (visible.isEmpty()) return 0;
    return std::clamp(visible.top(), 0, std::max(0, height() - kRulerHeight));
}

bool TimelineTrackView::inRuler(double y) const {
    const int top = rulerTop();
    return y >= top && y < top + kRulerHeight;
}

int TimelineTrackView::visiblePosAt(double y) const {
    if (y < kRulerHeight || inRuler(y) || visibleRows_.empty()) return -1;
    const int pos = static_cast<int>((y - kRulerHeight) / kRowHeight);
    return pos >= 0 && pos < static_cast<int>(visibleRows_.size()) ? pos : -1;
}

int TimelineTrackView::rowAt(double y) const {
    const int pos = visiblePosAt(y);
    if (pos < 0) return -1;
    return visibleRows_[static_cast<size_t>(pos)];
}

int TimelineTrackView::visiblePosFor(int row) const {
    for (int pos = 0; pos < static_cast<int>(visibleRows_.size()); ++pos) {
        if (visibleRows_[static_cast<size_t>(pos)] == row) return pos;
    }
    return -1;
}

double TimelineTrackView::rowTop(int pos) const {
    return kRulerHeight + pos * kRowHeight;
}

int TimelineTrackView::groupTrackCount(long actionTag) const {
    int count = 0;
    for (const RowView& row : rows_) {
        if (!row.groupHeader && row.actionTag == actionTag) ++count;
    }
    return count;
}

bool TimelineTrackView::groupKeyNear(long actionTag, double x, int* frameOut) const {
    int best = -1;
    double bestDist = 7.0;
    for (const RowView& row : rows_) {
        if (row.groupHeader || row.actionTag != actionTag) continue;
        for (const KeyView& key : row.keys) {
            if (key.frame < viewStart_ || key.frame > viewEnd_) continue;
            const double dist = std::fabs(xFor(key.frame) - x);
            if (dist <= bestDist) {
                bestDist = dist;
                best = key.frame;
            }
        }
    }
    if (best < 0) return false;
    if (frameOut) *frameOut = best;
    return true;
}

std::vector<core::AnimKeyRef> TimelineTrackView::groupKeysAt(long actionTag,
                                                             int frame) const {
    std::vector<core::AnimKeyRef> refs;
    for (const RowView& row : rows_) {
        if (row.groupHeader || row.actionTag != actionTag) continue;
        for (const KeyView& key : row.keys) {
            if (key.frame == frame) {
                refs.push_back({row.actionTag, row.property, key.frame});
            }
        }
    }
    return refs;
}

int TimelineTrackView::rowIndexFor(long actionTag, const std::string& property) const {
    for (int i = 0; i < static_cast<int>(rows_.size()); ++i) {
        if (rows_[static_cast<size_t>(i)].actionTag == actionTag &&
            rows_[static_cast<size_t>(i)].property == property) {
            return i;
        }
    }
    return -1;
}

bool TimelineTrackView::keyNear(int row, double x, int* frameOut) const {
    const RowView& r = rows_[static_cast<size_t>(row)];
    int best = -1;
    double bestDist = 7.0;
    for (const KeyView& key : r.keys) {
        if (key.frame < viewStart_ || key.frame > viewEnd_) continue;
        const double dist = std::fabs(xFor(key.frame) - x);
        if (dist <= bestDist) {
            bestDist = dist;
            best = key.frame;
        }
    }
    if (best < 0) return false;
    if (frameOut) *frameOut = best;
    return true;
}

bool TimelineTrackView::isKeySelected(const core::AnimKeyRef& ref) const {
    for (const core::AnimKeyRef& selected : selection_) {
        if (sameKeyRef(selected, ref)) return true;
    }
    return false;
}

void TimelineTrackView::notifySelection() {
    if (selectionChanged) selectionChanged(selection_);
    update();
}

void TimelineTrackView::toggleKeySelection(const core::AnimKeyRef& ref) {
    for (auto it = selection_.begin(); it != selection_.end(); ++it) {
        if (sameKeyRef(*it, ref)) {
            selection_.erase(it);
            return;
        }
    }
    selection_.push_back(ref);
}

void TimelineTrackView::addKeySelection(const core::AnimKeyRef& ref) {
    if (!isKeySelected(ref)) selection_.push_back(ref);
}

void TimelineTrackView::clearSelection() {
    if (selection_.empty()) return;
    selection_.clear();
    notifySelection();
}

void TimelineTrackView::clampView() {
    const int fullSpan = std::max(1, rangeEnd_ - rangeStart_);
    int span = std::clamp(viewEnd_ - viewStart_, 1, fullSpan);
    int start = viewStart_;
    if (start < rangeStart_) start = rangeStart_;
    if (start + span > rangeEnd_) start = rangeEnd_ - span;
    if (start < rangeStart_) start = rangeStart_;
    viewStart_ = start;
    viewEnd_ = start + span;
}

void TimelineTrackView::followFrame(int frame) {
    if (frame >= viewStart_ && frame <= viewEnd_) return;
    const int span = std::max(1, viewEnd_ - viewStart_);
    int start = frame - span / 2;
    start = std::clamp(start, rangeStart_, std::max(rangeStart_, rangeEnd_ - span));
    viewStart_ = start;
    viewEnd_ = start + span;
    notifyViewChanged();
}

void TimelineTrackView::zoomBy(double factor, double anchorX) {
    if (factor <= 0.0) return;
    const QRectF area = timelineRect();
    const double fullSpan = std::max(1, rangeEnd_ - rangeStart_);
    const double span = std::max(1, viewEnd_ - viewStart_);
    const double clampedX = std::clamp(anchorX, area.left(), area.right());
    const double anchorFrame = frameAtPrecise(clampedX);

    const double newSpan =
        std::clamp(std::round(span / factor), 1.0, fullSpan);
    const double t = (clampedX - area.left()) / std::max(1.0, area.width());
    double newStart = anchorFrame - t * newSpan;
    newStart = std::clamp(std::round(newStart), double(rangeStart_),
                          double(rangeEnd_) - newSpan);
    viewStart_ = static_cast<int>(newStart);
    viewEnd_ = viewStart_ + static_cast<int>(std::lround(newSpan));
    clampView();
    update();
    notifyViewChanged();
}

void TimelineTrackView::panByPixels(double dx) {
    const QRectF area = timelineRect();
    const int span = std::max(1, viewEnd_ - viewStart_);
    const int delta = static_cast<int>(std::lround(dx * (span / std::max(1.0, area.width()))));
    const int oldStart = viewStart_;
    viewStart_ = std::clamp(viewStart_ + delta, rangeStart_,
                            std::max(rangeStart_, rangeEnd_ - span));
    viewEnd_ = viewStart_ + span;
    update();
    if (viewStart_ != oldStart) notifyViewChanged();
}

void TimelineTrackView::updateBandSelection() {
    if (visibleRows_.empty()) {
        selection_ = bandBase_;
        notifySelection();
        return;
    }
    const QRectF r = QRectF(pressPos_, lastPos_).normalized();
    std::vector<core::AnimKeyRef> selection = bandBase_;

    int firstPos = visiblePosAt(r.top());
    int lastPos = visiblePosAt(r.bottom());
    if (firstPos < 0) firstPos = 0;
    if (lastPos < 0) lastPos = static_cast<int>(visibleRows_.size()) - 1;
    firstPos = std::clamp(firstPos, 0, static_cast<int>(visibleRows_.size()) - 1);
    lastPos = std::clamp(lastPos, 0, static_cast<int>(visibleRows_.size()) - 1);

    const int frameA = frameAt(std::min(r.left(), r.right()));
    const int frameB = frameAt(std::max(r.left(), r.right()));

    for (int pos = firstPos; pos <= lastPos; ++pos) {
        const RowView& view = rows_[static_cast<size_t>(visibleRows_[static_cast<size_t>(pos)])];
        for (const KeyView& key : view.keys) {
            if (key.frame < std::min(frameA, frameB) || key.frame > std::max(frameA, frameB)) {
                continue;
            }
            core::AnimKeyRef ref{view.actionTag, view.property, key.frame};
            bool exists = false;
            for (const core::AnimKeyRef& selected : selection) {
                if (sameKeyRef(selected, ref)) {
                    exists = true;
                    break;
                }
            }
            if (!exists) selection.push_back(ref);
        }
    }

    selection_ = std::move(selection);
    notifySelection();
}

void TimelineTrackView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), QColor(30, 32, 37));

    // Left label column
    p.fillRect(QRect(0, 0, kLabelWidth, height()), QColor(35, 37, 43));
    p.setPen(QColor(52, 55, 62));
    p.drawLine(kLabelWidth, 0, kLabelWidth, height());

    const QRectF area = timelineRect();
    const QFontMetrics fm(p.font());

    const double span = std::max(1, viewEnd_ - viewStart_);
    const double pxPerFrame = area.width() / span;
    const int step = chooseStep(pxPerFrame);
    const int firstTick =
        static_cast<int>(std::ceil(viewStart_ / double(step))) * step;
    for (int tick = firstTick; tick <= viewEnd_; tick += step) {
        const double x = xFor(tick);
        p.setPen(QPen(QColor(43, 46, 52), 1.0, Qt::DotLine));
        p.drawLine(QPointF(x, kRulerHeight + 1), QPointF(x, height() - 2));
    }

    // Rows
    bool hasHeaders = false;
    for (const RowView& row : rows_) hasHeaders = hasHeaders || row.groupHeader;

    for (int pos = 0; pos < static_cast<int>(visibleRows_.size()); ++pos) {
        const RowView& row =
            rows_[static_cast<size_t>(visibleRows_[static_cast<size_t>(pos)])];
        const int top = static_cast<int>(rowTop(pos));
        const QRect rowRect(0, top, width(), kRowHeight);
        bool rowSelected = false;
        for (const core::AnimKeyRef& ref : selection_) {
            if (ref.actionTag == row.actionTag &&
                (row.groupHeader || ref.property == row.property)) {
                rowSelected = true;
                break;
            }
        }

        const bool nodeHighlighted = isNodeHighlighted(row.actionTag);
        if (row.groupHeader) {
            QColor fill = rowSelected ? QColor(52, 59, 70) : QColor(41, 44, 51);
            if (nodeHighlighted) fill = QColor(44, 66, 98);
            p.fillRect(rowRect, fill);
        } else if (rowSelected) {
            p.fillRect(rowRect, QColor(48, 55, 66));
        } else if (nodeHighlighted) {
            p.fillRect(rowRect, pos % 2 == 1 ? QColor(36, 50, 70) : QColor(34, 46, 64));
        } else if (pos % 2 == 1) {
            p.fillRect(rowRect, QColor(33, 35, 40));
        }
        if (nodeHighlighted) {
            // Accent bar on the label column, like the hierarchy selection.
            p.fillRect(QRect(0, top, 3, kRowHeight), QColor(86, 156, 245));
        }

        QFont font = p.font();
        font.setBold(row.groupHeader);
        p.setFont(font);
        p.setPen(row.groupHeader ? QColor(226, 231, 239) : QColor(206, 211, 220));

        int textX = hasHeaders ? (row.groupHeader ? 22 : 30) : 10;
        const int textRight = kLabelWidth - 10;
        if (row.groupHeader) {
            // Fold triangle: points right when collapsed, down when expanded.
            const double cy = top + kRowHeight / 2.0;
            const bool collapsed = isGroupCollapsed(row.actionTag);
            QPolygonF triangle;
            if (collapsed) {
                triangle << QPointF(10.0, cy - 4.0) << QPointF(10.0, cy + 4.0)
                         << QPointF(16.0, cy);
            } else {
                triangle << QPointF(9.0, cy - 2.0) << QPointF(17.0, cy - 2.0)
                         << QPointF(13.0, cy + 4.0);
            }
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(150, 157, 170));
            p.drawPolygon(triangle);
            p.setPen(QColor(226, 231, 239));

            const int count = groupTrackCount(row.actionTag);
            const QString countText = QString::number(count);
            const int countWidth = fm.horizontalAdvance(countText) + 6;
            p.setPen(QColor(120, 126, 138));
            p.drawText(QRect(textRight - countWidth, top, countWidth, kRowHeight),
                       Qt::AlignVCenter | Qt::AlignRight, countText);
            p.setPen(QColor(226, 231, 239));
            textX = 22;
        }
        const QRect textRect(textX, top, textRight - textX, kRowHeight);
        p.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft,
                   fm.elidedText(row.label, Qt::ElideRight, textRect.width()));

        const double cy = top + kRowHeight / 2.0;
        if (row.groupHeader) {
            // Node header summarizes the keys of every folded/unfolded track.
            std::vector<int> frames;
            for (const RowView& child : rows_) {
                if (child.groupHeader || child.actionTag != row.actionTag) continue;
                for (const KeyView& key : child.keys) {
                    if (key.frame < viewStart_ || key.frame > viewEnd_) continue;
                    if (std::find(frames.begin(), frames.end(), key.frame) == frames.end()) {
                        frames.push_back(key.frame);
                    }
                }
            }
            for (int frame : frames) {
                bool selected = false;
                for (const core::AnimKeyRef& ref : selection_) {
                    if (ref.actionTag == row.actionTag && ref.frame == frame) {
                        selected = true;
                        break;
                    }
                }
                KeyView summary;
                summary.frame = frame;
                summary.tween = true;
                drawKey(p, QPointF(xFor(frame), cy), summary, selected, !selected);
            }
            continue;
        }

        for (const KeyView& key : row.keys) {
            if (key.frame < viewStart_ || key.frame > viewEnd_) continue;
            core::AnimKeyRef ref{row.actionTag, row.property, key.frame};
            drawKey(p, QPointF(xFor(key.frame), cy), key, isKeySelected(ref));
        }
    }

    // Ghosts for keys being dragged as a group.
    if (handle_ == Handle::DragKeys && dragDelta_ != 0) {
        for (const core::AnimKeyRef& ref : dragRefs_) {
            const int row = rowIndexFor(ref.actionTag, ref.property);
            if (row < 0) continue;
            const int pos = visiblePosFor(row);
            if (pos < 0) continue; // row folded away
            const RowView& view = rows_[static_cast<size_t>(row)];
            const auto keyIt = std::find_if(
                view.keys.begin(), view.keys.end(),
                [&ref](const KeyView& key) { return key.frame == ref.frame; });
            if (keyIt == view.keys.end()) continue;
            const int ghostFrame = ref.frame + dragDelta_;
            if (ghostFrame < viewStart_ || ghostFrame > viewEnd_) continue;
            const double cy = rowTop(pos) + kRowHeight / 2.0;
            drawKey(p, QPointF(xFor(ghostFrame), cy), *keyIt, true, true);
        }

        const QString tip = QStringLiteral("%1%2 帧")
                                .arg(dragDelta_ > 0 ? QStringLiteral("+") : QString())
                                .arg(dragDelta_);
        const QFontMetrics fm(p.font());
        const QSizeF tipSize(fm.horizontalAdvance(tip) + 14.0, 18.0);
        QPointF tipPos = lastPos_ + QPointF(14.0, -26.0);
        tipPos.setX(std::clamp(tipPos.x(), 4.0,
                               std::max(4.0, width() - tipSize.width() - 4.0)));
        tipPos.setY(std::clamp(tipPos.y(), 4.0,
                               std::max(4.0, height() - tipSize.height() - 4.0)));
        const QRectF tipRect(tipPos, tipSize);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(20, 22, 26, 225));
        p.drawRoundedRect(tipRect, 4.0, 4.0);
        p.setPen(QColor(255, 205, 90));
        p.drawText(tipRect, Qt::AlignCenter, tip);
    }

    // Rubber-band selection rectangle.
    if (handle_ == Handle::Band && bandActive_) {
        const QRectF band = QRectF(pressPos_, lastPos_).normalized();
        p.setBrush(QColor(96, 148, 224, 46));
        p.setPen(QPen(QColor(120, 172, 245), 1.0, Qt::DashLine));
        p.drawRect(band);
    }

    // Ruler, pinned to the top of the visible area so it never scrolls away
    // with the tracks (drawn after the rows so it covers rows scrolled under it).
    const int rulerY = rulerTop();
    p.fillRect(QRect(0, rulerY, kLabelWidth, kRulerHeight), QColor(35, 37, 43));
    p.fillRect(QRect(kLabelWidth, rulerY, width() - kLabelWidth, kRulerHeight),
               QColor(38, 40, 46));
    p.setPen(QColor(52, 55, 62));
    p.drawLine(0, rulerY + kRulerHeight, width(), rulerY + kRulerHeight);
    p.drawLine(kLabelWidth, rulerY, kLabelWidth, rulerY + kRulerHeight);
    for (int tick = firstTick; tick <= viewEnd_; tick += step) {
        const double x = xFor(tick);
        p.setPen(QPen(QColor(56, 60, 68), 1.0));
        p.drawLine(QPointF(x, rulerY + kRulerHeight - 5), QPointF(x, rulerY + kRulerHeight));
        p.setPen(QColor(132, 138, 150));
        p.drawText(QPointF(x + 3.0, rulerY + kRulerHeight - 7.0), QString::number(tick));
    }

    // Playhead
    if (frame_ >= viewStart_ && frame_ <= viewEnd_) {
        const double px = xFor(std::clamp(frame_, viewStart_, viewEnd_));
        p.setPen(QPen(QColor(240, 162, 62), 1.6));
        p.drawLine(QPointF(px, 0), QPointF(px, height()));
        p.setBrush(QColor(240, 162, 62));
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(px, rulerY + 2.5), 3.0, 3.0);
    }

    if (rows_.empty()) {
        p.setPen(QColor(140, 145, 156));
        p.drawText(QRect(kLabelWidth, kRulerHeight, width() - kLabelWidth,
                         height() - kRulerHeight),
                   Qt::AlignCenter,
                   QStringLiteral("暂无动画轨道\n选中节点后按 K 或点「K 关键帧」"));
    }
}

void TimelineTrackView::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::MiddleButton) {
        setFocus();
        handle_ = Handle::Pan;
        panPressViewStart_ = viewStart_;
        panPressX_ = event->position().x();
        return;
    }
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }

    setFocus();
    pressPos_ = event->position();
    lastPos_ = pressPos_;
    const double x = event->position().x();
    const double y = event->position().y();
    const auto mods = event->modifiers();
    const bool additive = mods.testFlag(Qt::ShiftModifier) ||
                          mods.testFlag(Qt::ControlModifier) ||
                          mods.testFlag(Qt::MetaModifier);

    if (inRuler(y)) {
        handle_ = Handle::Scrub;
        if (seeked) seeked(frameAt(x));
        return;
    }

    const int row = rowAt(y);
    if (x < kLabelWidth) {
        if (row >= 0) {
            const RowView& view = rows_[static_cast<size_t>(row)];
            if (view.groupHeader && x < 26.0) {
                setGroupCollapsed(view.actionTag, !isGroupCollapsed(view.actionTag));
                handle_ = Handle::None;
                return;
            }
            clearSelection();
            if (trackActivated) trackActivated(view.actionTag, view.property);
        }
        return;
    }

    if (row < 0) {
        // Below the last track: only seek, never rubber-band across all rows.
        if (!additive) clearSelection();
        if (seeked) seeked(frameAt(x));
        return;
    }

    if (rows_[static_cast<size_t>(row)].groupHeader) {
        const RowView& group = rows_[static_cast<size_t>(row)];
        int hitFrame = 0;
        if (groupKeyNear(group.actionTag, x, &hitFrame)) {
            // The summary dot stands for every property keyed at that frame.
            const std::vector<core::AnimKeyRef> refs = groupKeysAt(group.actionTag, hitFrame);
            if (!additive) selection_.clear();
            for (const core::AnimKeyRef& ref : refs) addKeySelection(ref);
            notifySelection();
            if (!refs.empty() && keySelected) keySelected(refs.front());
            if (seeked) seeked(hitFrame);
            handle_ = Handle::DragKeys;
            dragAnchorFrame_ = hitFrame;
            dragDelta_ = 0;
            dragRefs_ = selection_;
            update();
            return;
        }
        if (!additive) clearSelection();
        if (seeked) seeked(frameAt(x));
        handle_ = Handle::Band;
        bandActive_ = false;
        bandBase_ = additive ? selection_ : std::vector<core::AnimKeyRef>{};
        return;
    }

    int hitFrame = 0;
    if (keyNear(row, x, &hitFrame)) {
        const RowView& view = rows_[static_cast<size_t>(row)];
        core::AnimKeyRef ref{view.actionTag, view.property, hitFrame};

        if (mods.testFlag(Qt::ControlModifier) || mods.testFlag(Qt::MetaModifier)) {
            toggleKeySelection(ref);
            notifySelection();
        } else if (mods.testFlag(Qt::ShiftModifier)) {
            addKeySelection(ref);
            notifySelection();
        } else if (!isKeySelected(ref)) {
            selection_ = {ref};
            notifySelection();
        }

        if (isKeySelected(ref)) {
            if (keySelected) keySelected(ref);
            if (seeked) seeked(hitFrame);
            handle_ = Handle::DragKeys;
            dragAnchorFrame_ = hitFrame;
            dragDelta_ = 0;
            dragRefs_ = selection_;
        }
        update();
        return;
    }

    // Empty timeline: seek there and start a rubber band if the mouse moves.
    if (!additive) clearSelection();
    if (seeked) seeked(frameAt(x));
    handle_ = Handle::Band;
    bandActive_ = false;
    bandBase_ = additive ? selection_ : std::vector<core::AnimKeyRef>{};
}

void TimelineTrackView::mouseMoveEvent(QMouseEvent* event) {
    lastPos_ = event->position();
    const double x = event->position().x();

    switch (handle_) {
    case Handle::Scrub:
        if (seeked) seeked(frameAt(x));
        return;
    case Handle::Pan: {
        const QRectF area = timelineRect();
        const int span = std::max(1, viewEnd_ - viewStart_);
        const double perPx = span / std::max(1.0, area.width());
        const int delta =
            static_cast<int>(std::lround((panPressX_ - x) * perPx));
        const int oldStart = viewStart_;
        viewStart_ = std::clamp(panPressViewStart_ + delta, rangeStart_,
                                std::max(rangeStart_, rangeEnd_ - span));
        viewEnd_ = viewStart_ + span;
        update();
        if (viewStart_ != oldStart) notifyViewChanged();
        return;
    }
    case Handle::DragKeys: {
        if (dragRefs_.empty()) return;
        int minFrame = dragRefs_.front().frame;
        int maxFrame = minFrame;
        for (const core::AnimKeyRef& ref : dragRefs_) {
            minFrame = std::min(minFrame, ref.frame);
            maxFrame = std::max(maxFrame, ref.frame);
        }
        int delta = frameAt(x) - dragAnchorFrame_;
        delta = std::clamp(delta, rangeStart_ - minFrame, rangeEnd_ - maxFrame);
        if (delta != dragDelta_) {
            dragDelta_ = delta;
            update();
        }
        return;
    }
    case Handle::Band: {
        if (!bandActive_ &&
            (lastPos_ - pressPos_).manhattanLength() > kBandThreshold) {
            bandActive_ = true;
        }
        if (bandActive_) updateBandSelection();
        return;
    }
    case Handle::None:
        break;
    }
    QWidget::mouseMoveEvent(event);
}

void TimelineTrackView::mouseReleaseEvent(QMouseEvent* event) {
    if (handle_ == Handle::DragKeys) {
        const int delta = dragDelta_;
        const std::vector<core::AnimKeyRef> refs = dragRefs_;
        dragRefs_.clear();
        dragDelta_ = 0;
        handle_ = Handle::None;
        if (delta != 0 && keysMoved) {
            keysMoved(refs, delta);
        } else {
            update();
        }
        return;
    }
    if (handle_ == Handle::Band) {
        bandActive_ = false;
        bandBase_.clear();
        handle_ = Handle::None;
        update();
        return;
    }
    handle_ = Handle::None;
    QWidget::mouseReleaseEvent(event);
}

void TimelineTrackView::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) return;

    const double x = event->position().x();
    if (inRuler(event->position().y())) {
        fitView();
        return;
    }

    const int row = rowAt(event->position().y());
    if (row < 0) return;
    const RowView& view = rows_[static_cast<size_t>(row)];

    if (view.groupHeader) {
        if (x < kLabelWidth) {
            setGroupCollapsed(view.actionTag, !isGroupCollapsed(view.actionTag));
            return;
        }
        int hitFrame = 0;
        if (groupKeyNear(view.actionTag, x, &hitFrame)) {
            const std::vector<core::AnimKeyRef> refs = groupKeysAt(view.actionTag, hitFrame);
            if (!refs.empty()) {
                selection_ = refs;
                notifySelection();
                if (keySelected) keySelected(refs.front());
                if (seeked) seeked(hitFrame);
                if (keyDoubleClicked) keyDoubleClicked(refs.front());
            }
        }
        return;
    }
    if (x < kLabelWidth) return;

    int hitFrame = 0;
    if (keyNear(row, x, &hitFrame)) {
        core::AnimKeyRef ref{view.actionTag, view.property, hitFrame};
        if (!isKeySelected(ref)) {
            selection_ = {ref};
            notifySelection();
        }
        if (keySelected) keySelected(ref);
        if (keyDoubleClicked) keyDoubleClicked(ref);
        return;
    }

    if (rowDoubleClicked) rowDoubleClicked(view.actionTag, view.property, frameAt(x));
}

void TimelineTrackView::wheelEvent(QWheelEvent* event) {
    const QPoint delta = event->angleDelta();
    if (event->modifiers().testFlag(Qt::ControlModifier) ||
        event->modifiers().testFlag(Qt::MetaModifier)) {
        zoomBy(std::pow(1.0015, delta.y()), event->position().x());
        event->accept();
        return;
    }
    if (event->modifiers().testFlag(Qt::ShiftModifier) || delta.x() != 0) {
        const int amount = delta.x() != 0 ? delta.x() : delta.y();
        panByPixels(-amount * 0.5);
        event->accept();
        return;
    }
    // Plain wheel: let the surrounding QScrollArea scroll vertically.
    QWidget::wheelEvent(event);
}

void TimelineTrackView::contextMenuEvent(QContextMenuEvent* event) {
    const int row = rowAt(event->pos().y());
    if (row < 0) return;
    const RowView& view = rows_[static_cast<size_t>(row)];
    if (view.groupHeader) {
        if (rowContextMenu) {
            rowContextMenu(view.actionTag, std::string(), frameAt(event->pos().x()),
                           event->globalPos());
        }
        return;
    }
    const double x = event->pos().x();
    if (x < kLabelWidth) return;

    int hitFrame = 0;
    if (keyNear(row, x, &hitFrame)) {
        core::AnimKeyRef ref{view.actionTag, view.property, hitFrame};
        if (!isKeySelected(ref)) {
            selection_ = {ref};
            notifySelection();
        }
        if (keyContextMenu) keyContextMenu(ref, event->globalPos());
    } else if (rowContextMenu) {
        rowContextMenu(view.actionTag, view.property, frameAt(x), event->globalPos());
    }
}

bool TimelineTrackView::event(QEvent* event) {
    // Claim Delete/Backspace while keys are selected so the window-level
    // "delete node" action does not fire instead.
    if (event->type() == QEvent::ShortcutOverride && !selection_.empty()) {
        const auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Delete ||
            keyEvent->key() == Qt::Key_Backspace) {
            event->accept();
            return true;
        }
    }
    return QWidget::event(event);
}

void TimelineTrackView::keyPressEvent(QKeyEvent* event) {
    if (event->matches(QKeySequence::SelectAll) && selectAllRequested) {
        selectAllRequested();
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::Copy) && copyRequested) {
        copyRequested();
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::Paste) && pasteRequested) {
        pasteRequested();
        event->accept();
        return;
    }

    switch (event->key()) {
    case Qt::Key_Delete:
    case Qt::Key_Backspace:
        if (!selection_.empty() && deleteRequested) {
            deleteRequested();
            event->accept();
            return;
        }
        break;
    case Qt::Key_Space:
        if (togglePlaybackRequested) {
            togglePlaybackRequested();
            event->accept();
            return;
        }
        break;
    case Qt::Key_Left:
        if (event->modifiers().testFlag(Qt::ShiftModifier)) {
            if (jumpKeyRequested) jumpKeyRequested(-1);
        } else if (stepRequested) {
            stepRequested(-1);
        }
        event->accept();
        return;
    case Qt::Key_Right:
        if (event->modifiers().testFlag(Qt::ShiftModifier)) {
            if (jumpKeyRequested) jumpKeyRequested(1);
        } else if (stepRequested) {
            stepRequested(1);
        }
        event->accept();
        return;
    case Qt::Key_Home:
        if (seekEdgeRequested) seekEdgeRequested(0);
        event->accept();
        return;
    case Qt::Key_End:
        if (seekEdgeRequested) seekEdgeRequested(1);
        event->accept();
        return;
    case Qt::Key_Escape:
        if (!selection_.empty()) {
            clearSelection();
            event->accept();
            return;
        }
        break;
    default:
        break;
    }
    QWidget::keyPressEvent(event);
}

void TimelineTrackView::drawKey(QPainter& p,
                                const QPointF& center,
                                const KeyView& key,
                                bool selected,
                                bool ghost) const {
    QColor fill;
    if (!key.tween) {
        fill = QColor(80, 85, 95);
    } else if (key.easingType == -1) {
        fill = QColor(235, 150, 70);
    } else if (key.easingType > 0) {
        fill = QColor(116, 170, 240);
    } else {
        fill = QColor(185, 190, 200);
    }

    p.save();
    if (ghost) p.setOpacity(0.65);
    p.translate(center);
    p.rotate(45.0);
    const QRectF diamond(-4.2, -4.2, 8.4, 8.4);
    p.setBrush(key.tween ? fill : Qt::NoBrush);
    p.setPen(QPen(selected ? QColor(255, 205, 90) : QColor(24, 26, 30),
                  selected ? 2.0 : 1.0));
    p.drawRect(diamond);
    p.restore();
}

int TimelineTrackView::chooseStep(double pxPerFrame) {
    static const int kCandidates[] = {1, 2, 5, 10, 20, 30, 60, 120, 300, 600, 1200, 3000};
    for (int step : kCandidates) {
        if (step * pxPerFrame >= 44.0) return step;
    }
    return 6000;
}

} // namespace csdstudio::app
