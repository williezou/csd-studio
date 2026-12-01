#include "app/CsdFileType.h"

#include <QFile>
#include <QXmlStreamReader>

namespace csdstudio::app {

QString csdFileTypeName(CsdFileType type) {
    switch (type) {
    case CsdFileType::Scene:
        return QStringLiteral("Scene");
    case CsdFileType::Layer:
        return QStringLiteral("Layer");
    case CsdFileType::Node:
        return QStringLiteral("Node");
    case CsdFileType::Unknown:
        break;
    }
    return {};
}

QString csdFileTypeDisplayName(CsdFileType type) {
    switch (type) {
    case CsdFileType::Scene:
        return QStringLiteral("场景 (Scene)");
    case CsdFileType::Layer:
        return QStringLiteral("图层 (Layer)");
    case CsdFileType::Node:
        return QStringLiteral("节点 (Node)");
    case CsdFileType::Unknown:
        break;
    }
    return QStringLiteral("未知类型");
}

CsdFileType csdFileTypeFromString(const QString& typeName) {
    if (typeName.compare(QLatin1String("Scene"), Qt::CaseInsensitive) == 0) {
        return CsdFileType::Scene;
    }
    if (typeName.compare(QLatin1String("Layer"), Qt::CaseInsensitive) == 0) {
        return CsdFileType::Layer;
    }
    if (typeName.compare(QLatin1String("Node"), Qt::CaseInsensitive) == 0) {
        return CsdFileType::Node;
    }
    return CsdFileType::Unknown;
}

CsdFileType readCsdFileType(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) return CsdFileType::Unknown;

    QXmlStreamReader reader(&file);
    int startElements = 0;
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement()) continue;

        if (reader.name() == QLatin1String("PropertyGroup")) {
            return csdFileTypeFromString(
                reader.attributes().value(QLatin1String("Type")).toString());
        }

        // PropertyGroup is a direct child of <GameFile>; stopping early keeps the
        // resource tree from scanning large scene bodies just to show a type tag.
        if (++startElements > 64) break;
    }
    return CsdFileType::Unknown;
}

} // namespace csdstudio::app
