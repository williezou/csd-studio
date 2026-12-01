#pragma once

#include <QDataStream>
#include <QFileInfo>
#include <QIODevice>
#include <QMimeData>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace csdstudio::app {

// Payload written by the resource tree when dragging a file. InspectorPanel also
// accepts text/uri-list so files can be dragged in from Finder.
inline constexpr const char* kResourcePathMimeType = "application/x-csdstudio-resource-path";

inline QStringList localResourcePathsFromMime(const QMimeData* mime) {
    QStringList paths;
    if (!mime) return paths;
    const QString format = QString::fromLatin1(kResourcePathMimeType);
    if (mime->hasFormat(format)) {
        const QString path = QString::fromUtf8(mime->data(format)).trimmed();
        if (!path.isEmpty()) paths.push_back(path);
    }
    if (mime->hasUrls()) {
        for (const QUrl& url : mime->urls()) {
            if (!url.isLocalFile()) continue;
            const QString path = url.toLocalFile();
            if (!path.isEmpty()) paths.push_back(path);
        }
    }
    paths.removeDuplicates();
    return paths;
}

inline QString localResourcePathFromMime(const QMimeData* mime) {
    const QStringList paths = localResourcePathsFromMime(mime);
    return paths.isEmpty() ? QString() : paths.first();
}

inline bool isLocalFileFromMime(const QMimeData* mime) {
    const QString path = localResourcePathFromMime(mime);
    return !path.isEmpty() && QFileInfo(path).isFile();
}

// A single frame dragged out of an expanded `.plist` in the resource tree.
// `plistPath` is relative to the cocosstudio root, exactly as it must be stored
// in a Sprite's FileData.
inline constexpr const char* kAtlasFrameMimeType = "application/x-csdstudio-atlas-frame";

struct AtlasFrameDragPayload {
    QString plistPath;
    QString frameName;
    QSize sourceSize;
};

inline QByteArray encodeAtlasFrameDragPayload(const AtlasFrameDragPayload& payload) {
    QByteArray bytes;
    QDataStream out(&bytes, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_0);
    out << payload.plistPath << payload.frameName << payload.sourceSize;
    return bytes;
}

inline bool decodeAtlasFrameDragPayload(const QMimeData* mime, AtlasFrameDragPayload* payload) {
    if (!mime || !payload || !mime->hasFormat(QString::fromLatin1(kAtlasFrameMimeType))) {
        return false;
    }
    QByteArray bytes = mime->data(QString::fromLatin1(kAtlasFrameMimeType));
    QDataStream in(&bytes, QIODevice::ReadOnly);
    in.setVersion(QDataStream::Qt_6_0);
    in >> payload->plistPath >> payload->frameName >> payload->sourceSize;
    return in.status() == QDataStream::Ok && !payload->frameName.isEmpty();
}

} // namespace csdstudio::app
