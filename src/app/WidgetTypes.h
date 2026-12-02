#pragma once

#include <algorithm>
#include <string>
#include <vector>

namespace csdstudio::app {

// Custom drag-and-drop format used when a widget is dragged from the 控件 (WidgetBox)
// panel onto the canvas. Payload is the UTF-8 ctype, e.g. "SpriteObjectData".
inline constexpr const char* kWidgetCtypeMimeType = "application/x-csdstudio-widget";

// Node clipboard payload (JSON array of <AbstractNodeData> XML slices).
inline constexpr const char* kNodeClipboardMimeType = "application/x-csdstudio-nodes";

// Pseudo-ctype emitted by the 控件 palette entry that asks for a CustomClassName.
inline constexpr const char* kCustomWidgetCtype = "CustomWidgetData";

// Pseudo-ctype emitted by the 控件 palette entry that creates a SingleNode with
// CustomClassName="Spine" and the editor-side Spine preview attributes.
inline constexpr const char* kSpineWidgetCtype = "SpineWidgetData";

// True when `path` is `prefix` or lies inside it.
inline bool isScenePathPrefix(const std::vector<int>& prefix, const std::vector<int>& path) {
    if (path.size() < prefix.size()) return false;
    return std::equal(prefix.begin(), prefix.end(), path.begin());
}

// Drops paths whose ancestor is also selected (moving/removing both would double-apply).
inline std::vector<std::vector<int>> topLevelScenePaths(
    const std::vector<std::vector<int>>& paths) {
    std::vector<std::vector<int>> out;
    for (const auto& path : paths) {
        bool covered = false;
        for (const auto& other : paths) {
            if (other.size() < path.size() && isScenePathPrefix(other, path)) {
                covered = true;
                break;
            }
        }
        if (!covered) out.push_back(path);
    }
    return out;
}

// Containers that Cocos Studio allows dropping child widgets into.
inline bool ctypeAcceptsChildren(const std::string& ctype) {
    return ctype == "SingleNodeObjectData" || ctype == "PanelObjectData" ||
           ctype == "ScrollViewObjectData" || ctype == "ListViewObjectData" ||
           ctype == "PageViewObjectData" || ctype == "ButtonObjectData" ||
           ctype == "GameNodeObjectData" || ctype == "GameLayerObjectData";
}

} // namespace csdstudio::app
