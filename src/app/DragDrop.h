#pragma once

#include <QFileInfo>
#include <QMimeData>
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

} // namespace csdstudio::app
