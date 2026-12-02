#pragma once

#include <QWidget>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include "core/scene/SceneModel.h"

namespace csdstudio::app {

// Scrollable dope-sheet used by TimelinePanel.
//
// Interaction model follows Spine's timeline:
//  - click/drag the ruler to scrub, click a key to seek and select it
//  - Ctrl/Cmd-click toggles a key, Shift-click adds to the selection
//  - drag on empty timeline space to rubber-band select
//  - drag a selected key to move the whole selection, overwriting collisions
//  - double-click empty timeline space adds a key at that frame
//  - Ctrl/Cmd+wheel zooms around the cursor, Shift+wheel/middle-drag pans
class TimelineTrackView : public QWidget {
public:
    struct KeyView {
        int frame = 0;
        bool tween = true;
        int easingType = 0;
    };
    struct RowView {
        long actionTag = 0;
        std::string property;
        QString label;
        std::vector<KeyView> keys;
        // Synthetic row shown above a node's property tracks. Clicking its
        // triangle collapses/expands all of the node's tracks (Spine-style).
        bool groupHeader = false;
    };

    explicit TimelineTrackView(QWidget* parent = nullptr);

    void setData(std::vector<RowView> rows,
                 int rangeStart,
                 int rangeEnd,
                 int frame,
                 const std::vector<csdstudio::core::AnimKeyRef>& selection);
    void setCurrentFrame(int frame);
    void zoomIn();
    void zoomOut();
    void fitView();
    double zoomFactor() const;

    // Visible frame range / full editable range, exposed for the horizontal scrollbar.
    int rangeStart() const { return rangeStart_; }
    int rangeEnd() const { return rangeEnd_; }
    int viewStart() const { return viewStart_; }
    int viewEnd() const { return viewEnd_; }
    int viewSpan() const { return std::max(1, viewEnd_ - viewStart_); }
    int fullSpan() const { return std::max(1, rangeEnd_ - rangeStart_); }
    // Moves the visible window while keeping its span (scrollbar dragging).
    void setViewStart(int frame);

    // Track groups: one header per node, its property rows can be folded away.
    bool isGroupCollapsed(long actionTag) const;
    bool isRowVisible(long actionTag, const std::string& property) const;
    void setGroupCollapsed(long actionTag, bool collapsed);
    void setAllGroupsCollapsed(bool collapsed);
    void toggleAllGroups(); // collapses all when anything is expanded, else expands all
    void resetCollapsedGroups();

    // Nodes selected in the canvas / hierarchy: their tracks get highlighted.
    void setHighlightedNodes(const std::vector<long>& actionTags);
    bool isNodeHighlighted(long actionTag) const;
    // Widget-local y range of the first highlighted node's rows, for scrolling
    // it into view. Returns false when no highlighted node has a track.
    bool highlightedRowSpan(int* top, int* bottom) const;

    std::function<void(int)> seeked;
    std::function<void(const csdstudio::core::AnimKeyRef&)> keySelected;
    std::function<void(const std::vector<csdstudio::core::AnimKeyRef>&)> selectionChanged;
    std::function<void(const std::vector<csdstudio::core::AnimKeyRef>&, int)> keysMoved;
    std::function<void(const csdstudio::core::AnimKeyRef&)> keyDoubleClicked;
    std::function<void(const csdstudio::core::AnimKeyRef&, const QPoint&)> keyContextMenu;
    std::function<void(long, const std::string&, int, const QPoint&)> rowContextMenu;
    std::function<void(long, const std::string&, int)> rowDoubleClicked;
    std::function<void(long, const std::string&)> trackActivated;
    std::function<void()> deleteRequested;
    std::function<void()> selectAllRequested;
    std::function<void()> copyRequested;
    std::function<void()> pasteRequested;
    std::function<void()> togglePlaybackRequested;
    std::function<void(int)> stepRequested;     // +1 / -1 frame
    std::function<void(int)> jumpKeyRequested;  // next / previous key
    std::function<void(int)> seekEdgeRequested; // 0 = clip start, 1 = clip end
    std::function<void(double)> viewChanged;    // current zoom factor

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void contextMenuEvent(QContextMenuEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    bool event(QEvent*) override;

private:
    enum class Handle { None, Scrub, DragKeys, Band, Pan };

    QRectF timelineRect() const;
    double xFor(double frame) const;
    int frameAt(double x) const;
    double frameAtPrecise(double x) const;
    int rowAt(double y) const;          // logical index into rows_
    int visiblePosAt(double y) const;   // position into visibleRows_
    int visiblePosFor(int row) const;   // -1 when the row is collapsed away
    void rebuildVisibleRows();
    void updateRowHeight();
    double rowTop(int pos) const;
    int rulerTop() const;          // y of the sticky ruler in widget coordinates
    bool inRuler(double y) const;
    int groupTrackCount(long actionTag) const;
    bool groupKeyNear(long actionTag, double x, int* frameOut) const;
    std::vector<csdstudio::core::AnimKeyRef> groupKeysAt(long actionTag, int frame) const;
    int rowIndexFor(long actionTag, const std::string& property) const;
    bool keyNear(int row, double x, int* frameOut) const;

    bool isKeySelected(const csdstudio::core::AnimKeyRef& ref) const;
    void toggleKeySelection(const csdstudio::core::AnimKeyRef& ref);
    void addKeySelection(const csdstudio::core::AnimKeyRef& ref);
    void notifySelection();
    void updateBandSelection();
    void clearSelection();
    void clampView();
    void zoomBy(double factor, double anchorX);
    void panByPixels(double dx);
    void followFrame(int frame);
    void notifyViewChanged();

    void drawKey(QPainter& p,
                 const QPointF& center,
                 const KeyView& key,
                 bool selected,
                 bool ghost = false) const;
    static int chooseStep(double pxPerFrame);

    std::vector<RowView> rows_;
    std::vector<int> visibleRows_; // indices into rows_ after folding
    std::vector<long> collapsedGroups_;
    std::vector<long> highlightedNodes_;
    int rangeStart_ = 0; // full editable range (selected clip or whole animation)
    int rangeEnd_ = 0;
    int viewStart_ = 0;  // visible sub-range
    int viewEnd_ = 0;
    int frame_ = 0;
    std::vector<csdstudio::core::AnimKeyRef> selection_;

    Handle handle_ = Handle::None;
    QPointF pressPos_;
    QPointF lastPos_;
    int dragAnchorFrame_ = 0;
    int dragDelta_ = 0;
    std::vector<csdstudio::core::AnimKeyRef> dragRefs_;
    bool bandActive_ = false;
    std::vector<csdstudio::core::AnimKeyRef> bandBase_;
    int panPressViewStart_ = 0;
    double panPressX_ = 0.0;
};

} // namespace csdstudio::app
