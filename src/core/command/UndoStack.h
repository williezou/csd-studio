#pragma once

#include <string>
#include <vector>
#include "core/xml/XmlDocument.h"

namespace csdstudio::core {

struct UndoStep {
    std::string label;
    std::string mergeKey;
    // Sequential forward patches applied from step start, and sequential inverse patches in reverse order
    std::vector<BytePatch> forwardPatches;
    std::vector<BytePatch> inversePatches;
};

class UndoStack {
public:
    void clear();

    bool canUndo() const { return cursor_ > 0; }
    bool canRedo() const { return cursor_ < steps_.size(); }
    bool isDirty() const { return !cleanValid_ || cursor_ != cleanCursor_; }
    void markClean() {
        cleanValid_ = true;
        cleanCursor_ = cursor_;
    }

    std::string undoLabel() const { return canUndo() ? steps_[cursor_ - 1].label : ""; }
    std::string redoLabel() const { return canRedo() ? steps_[cursor_].label : ""; }

    // Records a newly executed step (after `forwardPatches` have already been applied to produce `doc`).
    // If `mergeKey` is non-empty and matches the top step's `mergeKey` (and the top step wasn't the clean point),
    // coalesces into the top step so continuous dragging/scrubbing undoes in one Ctrl+Z.
    void pushExecuted(UndoStep step);

    // Breaks coalescing so the next edit with the same mergeKey starts a fresh undo step (e.g. on mouse release).
    void sealMergeGroup();

    XmlDocument undo(const XmlDocument& current) const;
    void commitUndo() {
        if (cursor_ > 0) --cursor_;
        sealMergeGroup();
    }

    XmlDocument redo(const XmlDocument& current) const;
    void commitRedo() {
        if (cursor_ < steps_.size()) ++cursor_;
        sealMergeGroup();
    }

private:
    std::vector<UndoStep> steps_;
    size_t cursor_ = 0;
    size_t cleanCursor_ = 0;
    bool cleanValid_ = true;
    bool mergeOpen_ = false;
};

} // namespace csdstudio::core
