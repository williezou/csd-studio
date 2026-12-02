// Widget-level regression test for the Spine-style timeline interactions:
// key selection (Ctrl/Shift), rubber-band selection, group dragging, zooming,
// scrubbing and keyboard shortcuts.

#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPointF>
#include <QScrollArea>
#include <QScrollBar>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "app/panels/TimelineTrackView.h"

using namespace csdstudio::app;
using csdstudio::core::AnimKeyRef;

namespace {

constexpr int kLabelWidth = 232;
constexpr int kLeftPad = 8;
constexpr int kRightPad = 28;
constexpr int kRulerHeight = 20;
constexpr int kRowHeight = 21;

struct Harness {
    TimelineTrackView view;
    int seekedTo = -1;
    int seekCount = 0;
    int stepValue = 0;
    int jumpValue = 0;
    int edgeValue = -1;
    int playToggles = 0;
    int deleteRequests = 0;
    int selectAllRequests = 0;
    int copyRequests = 0;
    int pasteRequests = 0;
    int rowDoubleClicks = 0;
    std::vector<AnimKeyRef> selection;
    std::vector<AnimKeyRef> movedKeys;
    int movedDelta = 0;
    AnimKeyRef selectedKey;
    bool haveSelectedKey = false;
    double zoom = 1.0;
    int viewChanges = 0;

    Harness() {
        view.resize(800, 200);
        view.seeked = [this](int frame) {
            seekedTo = frame;
            ++seekCount;
        };
        view.selectionChanged = [this](const std::vector<AnimKeyRef>& keys) {
            selection = keys;
        };
        view.keySelected = [this](const AnimKeyRef& ref) {
            selectedKey = ref;
            haveSelectedKey = true;
        };
        view.keysMoved = [this](const std::vector<AnimKeyRef>& keys, int delta) {
            movedKeys = keys;
            movedDelta = delta;
        };
        view.rowDoubleClicked = [this](long, const std::string&, int) {
            ++rowDoubleClicks;
        };
        view.stepRequested = [this](int delta) { stepValue = delta; };
        view.jumpKeyRequested = [this](int delta) { jumpValue = delta; };
        view.seekEdgeRequested = [this](int edge) { edgeValue = edge; };
        view.togglePlaybackRequested = [this] { ++playToggles; };
        view.deleteRequested = [this] { ++deleteRequests; };
        view.selectAllRequested = [this] { ++selectAllRequests; };
        view.copyRequested = [this] { ++copyRequests; };
        view.pasteRequested = [this] { ++pasteRequests; };
        view.viewChanged = [this](double value) {
            zoom = value;
            ++viewChanges;
        };
        view.show();
        QApplication::processEvents();

        std::vector<TimelineTrackView::RowView> rows(2);
        rows[0].actionTag = 101;
        rows[0].property = "Position";
        rows[0].label = QStringLiteral("Sprite · 位置");
        rows[0].keys = {{0, true, 0}, {10, true, 0}, {20, false, 0}};
        rows[1].actionTag = 101;
        rows[1].property = "Scale";
        rows[1].label = QStringLiteral("Sprite · 缩放");
        rows[1].keys = {{5, true, 7}};
        view.setData(std::move(rows), 0, 60, 0, {});
        QApplication::processEvents();
    }

    double areaWidth() const {
        return view.width() - kLabelWidth - kLeftPad - kRightPad;
    }

    double xFor(int frame) const {
        return kLabelWidth + kLeftPad + (frame / 60.0) * areaWidth();
    }

    double rowY(int row) const {
        return kRulerHeight + row * kRowHeight + kRowHeight / 2.0;
    }

    QPointF point(int frame, int row) const { return QPointF(xFor(frame), rowY(row)); }

    void click(const QPointF& pos, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        const QPointF global = view.mapToGlobal(pos);
        QMouseEvent press(QEvent::MouseButtonPress, pos, global, Qt::LeftButton,
                          Qt::LeftButton, mods);
        QMouseEvent release(QEvent::MouseButtonRelease, pos, global, Qt::LeftButton,
                            Qt::NoButton, mods);
        QApplication::sendEvent(&view, &press);
        QApplication::sendEvent(&view, &release);
        QApplication::processEvents();
    }

    void drag(const QPointF& from, const QPointF& to) {
        const QPointF globalFrom = view.mapToGlobal(from);
        const QPointF globalTo = view.mapToGlobal(to);
        QMouseEvent press(QEvent::MouseButtonPress, from, globalFrom, Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        QMouseEvent move(QEvent::MouseMove, to, globalTo, Qt::NoButton, Qt::LeftButton,
                         Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, to, globalTo, Qt::LeftButton,
                            Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&view, &press);
        QApplication::sendEvent(&view, &move);
        QApplication::sendEvent(&view, &release);
        QApplication::processEvents();
    }

    void key(int keyValue, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        QKeyEvent event(QEvent::KeyPress, keyValue, mods);
        QApplication::sendEvent(&view, &event);
        QApplication::processEvents();
    }
};

bool sameFrame(const std::vector<AnimKeyRef>& keys, int frame) {
    for (const AnimKeyRef& ref : keys) {
        if (ref.frame == frame) return true;
    }
    return false;
}

void testTimelineTrackViewInteractions() {
    Harness h;

    // Click selects a key, seeks there, and reports the key's node/row.
    h.click(h.point(10, 0));
    assert(h.selection.size() == 1);
    assert(h.selection.front().frame == 10);
    assert(h.haveSelectedKey && h.selectedKey.frame == 10);
    assert(h.seekedTo == 10);

    // Ctrl-click extends the selection; Shift-click adds another row.
    h.click(h.point(20, 0), Qt::ControlModifier);
    assert(h.selection.size() == 2);
    h.click(h.point(5, 1), Qt::ShiftModifier);
    assert(h.selection.size() == 3);
    assert(sameFrame(h.selection, 5));

    // Dragging any selected key moves the whole selection by the frame delta.
    h.drag(h.point(10, 0), h.point(15, 0));
    assert(h.movedKeys.size() == 3);
    assert(h.movedDelta == 5);

    // Rubber band on empty track space selects intersecting keys only
    // (frames 2..22 in the first row: the keys at 10 and 20, not frame 0).
    h.drag(QPointF(h.xFor(2), h.rowY(0)), QPointF(h.xFor(22), h.rowY(0)));
    assert(h.selection.size() == 2);
    assert(!sameFrame(h.selection, 0));
    assert(sameFrame(h.selection, 10));
    assert(sameFrame(h.selection, 20));

    // Ruler scrubbing seeks continuously.
    const int beforeScrub = h.seekCount;
    {
        const QPointF from(h.xFor(30), 8);
        const QPointF to(h.xFor(40), 8);
        const QPointF globalFrom = h.view.mapToGlobal(from);
        const QPointF globalTo = h.view.mapToGlobal(to);
        QMouseEvent press(QEvent::MouseButtonPress, from, globalFrom, Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        QMouseEvent move(QEvent::MouseMove, to, globalTo, Qt::NoButton, Qt::LeftButton,
                         Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, to, globalTo, Qt::LeftButton,
                            Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&h.view, &press);
        QApplication::sendEvent(&h.view, &move);
        QApplication::sendEvent(&h.view, &release);
    }
    assert(h.seekCount >= beforeScrub + 2);
    assert(h.seekedTo == 40);

    // Delete and navigation shortcuts.
    h.key(Qt::Key_Delete);
    assert(h.deleteRequests == 1);
    h.key(Qt::Key_Right);
    assert(h.stepValue == 1);
    h.key(Qt::Key_Left, Qt::ShiftModifier);
    assert(h.jumpValue == -1);
    h.key(Qt::Key_Home);
    assert(h.edgeValue == 0);
    h.key(Qt::Key_End);
    assert(h.edgeValue == 1);
    h.key(Qt::Key_Space);
    assert(h.playToggles == 1);
    h.key(Qt::Key_A, Qt::ControlModifier);
    assert(h.selectAllRequests == 1);
    h.key(Qt::Key_C, Qt::ControlModifier);
    assert(h.copyRequests == 1);
    h.key(Qt::Key_V, Qt::ControlModifier);
    assert(h.pasteRequests == 1);

    // Double-clicking empty track space asks for a key at that frame.
    {
        const QPointF pos(h.xFor(30), h.rowY(0));
        const QPointF global = h.view.mapToGlobal(pos);
        QMouseEvent dbl(QEvent::MouseButtonDblClick, pos, global, Qt::LeftButton,
                        Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&h.view, &dbl);
    }
    assert(h.rowDoubleClicks == 1);

    // Zoom changes the visible window; the panel's horizontal scrollbar drives
    // setViewStart, which must clamp inside the full range.
    assert(std::fabs(h.view.zoomFactor() - 1.0) < 1e-6);
    h.view.zoomIn();
    assert(h.view.zoomFactor() > 1.0);
    assert(h.view.viewSpan() < h.view.fullSpan());
    const int beforePan = h.viewChanges;
    h.view.setViewStart(999999);
    assert(h.view.viewEnd() == h.view.rangeEnd());
    assert(h.view.viewStart() == h.view.rangeEnd() - h.view.viewSpan());
    assert(h.viewChanges > beforePan);
    h.view.setViewStart(-999999);
    assert(h.view.viewStart() == h.view.rangeStart());
    h.view.fitView();
    assert(h.view.viewSpan() == h.view.fullSpan());
    assert(std::fabs(h.view.zoomFactor() - 1.0) < 1e-6);
    assert(std::fabs(h.zoom - 1.0) < 1e-6);

    std::printf("[test_timeline_track_view] All tests passed!\n");
}

void testTimelineTrackViewCollapsing() {
    TimelineTrackView view;
    view.resize(800, 200);
    std::vector<AnimKeyRef> selection;
    int selectionNotifies = 0;
    view.selectionChanged = [&](const std::vector<AnimKeyRef>& keys) {
        selection = keys;
        ++selectionNotifies;
    };
    std::vector<AnimKeyRef> seekedRef;
    view.keySelected = [&](const AnimKeyRef& ref) { seekedRef = {ref}; };
    view.show();
    QApplication::processEvents();

    std::vector<TimelineTrackView::RowView> rows(3);
    rows[0].actionTag = 7;
    rows[0].label = QStringLiteral("Node");
    rows[0].groupHeader = true;
    rows[1].actionTag = 7;
    rows[1].property = "Position";
    rows[1].label = QStringLiteral("位置");
    rows[1].keys = {{0, true, 0}, {10, true, 0}};
    rows[2].actionTag = 7;
    rows[2].property = "Scale";
    rows[2].label = QStringLiteral("缩放");
    rows[2].keys = {{5, true, 0}};
    view.setData(std::move(rows), 0, 60, 0, {});
    QApplication::processEvents();

    assert(view.isRowVisible(7, "Position"));
    assert(view.isRowVisible(7, "Scale"));

    const QString shotPath = qEnvironmentVariable("CSDSTUDIO_TIMELINE_SHOT");
    if (!shotPath.isEmpty()) {
        QApplication::processEvents();
        view.grab().save(shotPath + QStringLiteral(".expanded.png"));
    }

    // Clicking the fold triangle hides both property tracks.
    const QPointF triangle(14.0, 30.5);
    const QPointF global = view.mapToGlobal(triangle);
    QMouseEvent press(QEvent::MouseButtonPress, triangle, global, Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, triangle, global, Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &press);
    QApplication::sendEvent(&view, &release);
    QApplication::processEvents();
    assert(view.isGroupCollapsed(7));
    assert(!view.isRowVisible(7, "Position"));
    assert(!view.isRowVisible(7, "Scale"));

    if (!shotPath.isEmpty()) {
        QApplication::processEvents();
        view.grab().save(shotPath + QStringLiteral(".collapsed.png"));
    }

    // The header still summarizes child keys: clicking frame 5 selects the
    // hidden Scale key and reveals which node it belongs to.
    const double x5 = kLabelWidth + kLeftPad + (5.0 / 60.0) * (800 - kLabelWidth - kLeftPad - kRightPad);
    const QPointF dot(x5, 30.5);
    const QPointF dotGlobal = view.mapToGlobal(dot);
    QMouseEvent dotPress(QEvent::MouseButtonPress, dot, dotGlobal, Qt::LeftButton,
                         Qt::LeftButton, Qt::NoModifier);
    QMouseEvent dotRelease(QEvent::MouseButtonRelease, dot, dotGlobal, Qt::LeftButton,
                           Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &dotPress);
    QApplication::sendEvent(&view, &dotRelease);
    QApplication::processEvents();
    assert(selection.size() == 1);
    assert(selection.front().property == "Scale");
    assert(selection.front().frame == 5);
    assert(seekedRef.size() == 1 && seekedRef.front().frame == 5);

    // Folding a group drops its keys from the selection: hidden keys must not
    // react to Delete or curve edits.
    view.setGroupCollapsed(7, false);
    assert(view.isRowVisible(7, "Scale"));
    assert(selection.size() == 1);
    view.setGroupCollapsed(7, true);
    assert(selection.empty());
    assert(selectionNotifies > 0);

    // A programmatic selection (K / paste / undo) re-expands its group so the
    // new keys are visible.
    std::vector<TimelineTrackView::RowView> again(3);
    again[0].actionTag = 7;
    again[0].groupHeader = true;
    again[0].label = QStringLiteral("Node");
    again[1].actionTag = 7;
    again[1].property = "Position";
    again[1].keys = {{0, true, 0}, {10, true, 0}};
    again[2].actionTag = 7;
    again[2].property = "Scale";
    again[2].keys = {{5, true, 0}};
    view.setData(again, 0, 60, 0, {{7, "Position", 10}});
    QApplication::processEvents();
    assert(!view.isGroupCollapsed(7));
    assert(view.isRowVisible(7, "Position"));

    // Toggle-all folds everything; folds survive a data refresh (edits/undo).
    view.setAllGroupsCollapsed(true);
    assert(view.isGroupCollapsed(7));
    view.setData(again, 0, 60, 0, {});
    assert(view.isGroupCollapsed(7));
    view.toggleAllGroups();
    assert(!view.isGroupCollapsed(7));

    std::printf("[test_timeline_track_view] Collapsing tests passed!\n");
}

void testStickyRuler() {
    QScrollArea scroll;
    scroll.resize(800, 160);
    auto* view = new TimelineTrackView;
    scroll.setWidget(view);
    scroll.setWidgetResizable(true);
    int seekedTo = -1;
    view->seeked = [&](int frame) { seekedTo = frame; };

    std::vector<TimelineTrackView::RowView> rows(30);
    for (int i = 0; i < 30; ++i) {
        rows[static_cast<size_t>(i)].actionTag = 1;
        rows[static_cast<size_t>(i)].property = "P" + std::to_string(i);
        rows[static_cast<size_t>(i)].label = QStringLiteral("row %1").arg(i);
        rows[static_cast<size_t>(i)].keys = {{30, true, 0}};
    }
    view->setData(std::move(rows), 0, 60, 0, {});
    scroll.show();
    QApplication::processEvents();

    scroll.verticalScrollBar()->setValue(scroll.verticalScrollBar()->maximum());
    QApplication::processEvents();
    const int offset = scroll.verticalScrollBar()->value();
    assert(offset > 0);

    // Clicking the top of the viewport hits the pinned ruler, not a track.
    const QPointF pos(kLabelWidth + kLeftPad + 0.5 * (view->width() - kLabelWidth - kLeftPad - kRightPad),
                      offset + 8.0);
    const QPointF global = view->mapToGlobal(pos);
    QMouseEvent press(QEvent::MouseButtonPress, pos, global, Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, pos, global, Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view, &press);
    QApplication::sendEvent(view, &release);
    assert(seekedTo == 30);

    const QString shotPath = qEnvironmentVariable("CSDSTUDIO_TIMELINE_SHOT");
    if (!shotPath.isEmpty()) scroll.grab().save(shotPath + QStringLiteral(".scrolled.png"));

    std::printf("[test_timeline_track_view] Sticky ruler test passed!\n");
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    testTimelineTrackViewInteractions();
    testTimelineTrackViewCollapsing();
    testStickyRuler();
    return 0;
}
