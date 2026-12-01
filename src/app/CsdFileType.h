#pragma once

#include <QString>

namespace csdstudio::app {

// The three CSD document kinds Cocos Studio writes to <PropertyGroup Type="...">.
enum class CsdFileType {
    Unknown,
    Scene,
    Layer,
    Node,
};

// Canonical English tag ("Scene", "Layer", "Node"), or an empty string.
QString csdFileTypeName(CsdFileType type);

// Human-readable label used by the resource preview ("场景 (Scene)" etc.).
QString csdFileTypeDisplayName(CsdFileType type);

CsdFileType csdFileTypeFromString(const QString& typeName);

// Reads only the <PropertyGroup Type="..."> header near the start of a .csd file.
// Returns Unknown when the file cannot be opened, is not a CSD, or has no valid type.
CsdFileType readCsdFileType(const QString& filePath);

} // namespace csdstudio::app
