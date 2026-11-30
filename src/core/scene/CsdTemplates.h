#pragma once

#include <string>

namespace csdstudio::core {

// New-document kinds supported by 文件 → 新建.
enum class NewFileKind {
    Scene,
    Layer,
    Node,
    SpriteSheet, // .csi atlas project (creation only; editing is TODO)
};

// Builds a minimal, Cocos Studio 3.10 compatible .csd document.
// `uuid` must be a unique identifier (QUuid::WithoutBraces).
std::string makeCsdTemplate(NewFileKind kind, const std::string& name, const std::string& uuid);

// Builds a minimal .csi (SpriteSheet / PlistInfo) project.
std::string makeCsiTemplate(const std::string& name, const std::string& uuid);

} // namespace csdstudio::core
