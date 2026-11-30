#pragma once

#include <string>

namespace csdstudio::app {

// Custom drag-and-drop format used when a widget is dragged from the 控件 (WidgetBox)
// panel onto the canvas. Payload is the UTF-8 ctype, e.g. "SpriteObjectData".
inline constexpr const char* kWidgetCtypeMimeType = "application/x-csdstudio-widget";

// Containers that Cocos Studio allows dropping child widgets into.
inline bool ctypeAcceptsChildren(const std::string& ctype) {
    return ctype == "SingleNodeObjectData" || ctype == "PanelObjectData" ||
           ctype == "ScrollViewObjectData" || ctype == "ListViewObjectData" ||
           ctype == "PageViewObjectData" || ctype == "ButtonObjectData" ||
           ctype == "GameNodeObjectData" || ctype == "GameLayerObjectData";
}

} // namespace csdstudio::app
