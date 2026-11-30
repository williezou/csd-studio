#include "core/command/UndoStack.h"

namespace csdstudio::core {

void UndoStack::clear() {
    steps_.clear();
    cursor_ = 0;
    cleanCursor_ = 0;
    cleanValid_ = true;
    mergeOpen_ = false;
}

void UndoStack::sealMergeGroup() {
    mergeOpen_ = false;
}

void UndoStack::pushExecuted(UndoStep step) {
    if (cursor_ < steps_.size()) {
        if (cleanValid_ && cleanCursor_ > cursor_) {
            cleanValid_ = false; // Saved state was on the discarded redo branch
        }
        steps_.resize(cursor_);
    }

    const bool atCleanPoint = cleanValid_ && (cursor_ == cleanCursor_);
    if (mergeOpen_ && !step.mergeKey.empty() && cursor_ > 0 && !atCleanPoint) {
        UndoStep& prev = steps_[cursor_ - 1];
        if (prev.mergeKey == step.mergeKey) {
            for (auto& fp : step.forwardPatches) {
                prev.forwardPatches.push_back(std::move(fp));
            }
            for (auto& ip : step.inversePatches) {
                prev.inversePatches.push_back(std::move(ip));
            }
            return;
        }
    }

    mergeOpen_ = !step.mergeKey.empty();
    steps_.push_back(std::move(step));
    cursor_ = steps_.size();
}

XmlDocument UndoStack::undo(const XmlDocument& current) const {
    if (!canUndo()) return current;
    const UndoStep& step = steps_[cursor_ - 1];
    XmlDocument doc = current;
    for (auto it = step.inversePatches.rbegin(); it != step.inversePatches.rend(); ++it) {
        doc = doc.applyPatch(*it);
    }
    return doc;
}

XmlDocument UndoStack::redo(const XmlDocument& current) const {
    if (!canRedo()) return current;
    const UndoStep& step = steps_[cursor_];
    XmlDocument doc = current;
    for (const auto& fp : step.forwardPatches) {
        doc = doc.applyPatch(fp);
    }
    return doc;
}

} // namespace csdstudio::core
