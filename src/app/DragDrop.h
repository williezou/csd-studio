#pragma once

#include <QFileInfo>
#include <QMimeData>
#include <QString>
#include <QUrl>

namespace csdstudio::app {

// Payload written by the resource tree when dragging a file. InspectorPanel also
// accepts text/uri-list so files can be dragged in from Finder.
inline constexpr const char* kResourcePathMimeType = "application/x-csdstudio-resource-path";

inline QString localResourcePathFromMime(const QMimeData* mime) {
    if (!mime) return {};
    const QString format = QString::fromLatin1(kResourcePathMimeType);
    if (mime->hasFormat(format)) {
        const QString path = QString::fromUtf8(mime->data(format)).trimmed();
        if (!path.isEmpty()) return path;
    }
    if (mime->hasUrls()) {
        for (const QUrl& url : mime->urls()) {
            if (!url.isLocalFile()) continue;
            const QString path = url.toLocalFile();
            if (!path.isEmpty()) return path;
        }
    }
    return {};
}

inline bool isLocalFileFromMime(const QMimeData* mime) {
    const QString path = localResourcePathFromMime(mime);
    return !path.isEmpty() && QFileInfo(path).isFile();
}

} // namespace csdstudio::app
