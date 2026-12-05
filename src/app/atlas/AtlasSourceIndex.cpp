#include "app/atlas/AtlasSourceIndex.h"

#include "app/PathUtils.h"
#include "core/scene/SceneModel.h"
#include "core/workspace/WorkspacePaths.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <QVector>
#include <QXmlStreamReader>

#include <algorithm>

namespace csdstudio::app {

namespace {

QString normalizedKey(const QString& value) {
    QString out = QDir::fromNativeSeparators(value.trimmed());
    while (out.startsWith(QLatin1Char('/'))) out.remove(0, 1);
    return out;
}

QString canonicalOrClean(const QString& path) {
    const QString canonical = QFileInfo(path).canonicalFilePath();
    return canonical.isEmpty() ? QDir::cleanPath(path) : canonical;
}

// Frame keys listed by one `.csi`, exactly as the exporter writes them into the
// atlas plist (forward slashes, relative to the cocosstudio root).
QStringList readCsiFrameKeys(const QString& csiPath) {
    QStringList keys;
    QFile file(csiPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return keys;
    QXmlStreamReader xml(&file);
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement() || xml.name() != QLatin1String("FilePathData")) continue;
        const QString key =
            normalizedKey(xml.attributes().value(QLatin1String("Path")).toString());
        if (!key.isEmpty() && !keys.contains(key)) keys.append(key);
    }
    return keys;
}

// `<cocosstudio>/<rel>/<name>.csi` exports to `<res>/<rel>/<name>.plist`, so the
// plist's workspace-relative path is the csi's relative path with a new suffix.
QString plistRelativeForCsi(const core::WorkspacePaths& paths, const QString& csiPath) {
    const QString root = pathToQString(paths.csdRoot());
    if (root.isEmpty()) return {};
    QString relative = QDir(root).relativeFilePath(csiPath);
    if (relative.startsWith(QLatin1String(".."))) return {};
    relative.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (relative.endsWith(QLatin1String(".csi"), Qt::CaseInsensitive)) {
        relative.chop(4);
        relative += QStringLiteral(".plist");
    }
    return relative;
}

// Direct keys of the top-level "frames" dict of a TexturePacker/Cocos plist.
QStringList plistFrameKeys(const QString& absolutePath) {
    QStringList keys;
    QFile file(absolutePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return keys;

    QXmlStreamReader xml(&file);
    int depth = 0;
    int framesDictDepth = -1;
    bool expectFramesDict = false;

    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::StartElement) {
            const QString name = xml.name().toString();
            ++depth;
            if (expectFramesDict) {
                expectFramesDict = false;
                if (name == QLatin1String("dict")) framesDictDepth = depth;
                continue;
            }
            if (name == QLatin1String("key")) {
                const QString text = xml.readElementText();
                if (framesDictDepth < 0) {
                    if (text == QLatin1String("frames")) expectFramesDict = true;
                } else if (depth == framesDictDepth + 1) {
                    keys.append(text);
                }
                // readElementText() consumed the matching </key>; undo the depth bump.
                --depth;
                continue;
            }
        } else if (token == QXmlStreamReader::EndElement) {
            if (framesDictDepth >= 0 && depth == framesDictDepth) break;
            --depth;
        }
    }
    return keys;
}

bool plistExists(const core::WorkspacePaths& paths, const QString& relative) {
    return !paths.resolveAsset(relative.toStdString()).empty();
}

} // namespace

bool findAtlasSourceMatch(const core::WorkspacePaths& paths,
                          const QString& imagePath,
                          const QString& preferredPlist,
                          AtlasSourceMatch* out) {
    if (out) *out = AtlasSourceMatch{};
    const QString chosen = imagePath.trimmed();
    if (chosen.isEmpty()) return false;

    const QString csdRoot = pathToQString(paths.csdRoot());
    if (csdRoot.isEmpty()) return false;

    // Normalized path of the chosen image relative to the cocosstudio (or res) root,
    // which is exactly what a `.csi` / plist frame key stores. Absolute paths outside
    // both roots leave it empty and are matched by canonical path instead.
    QString chosenRel;
    QString chosenAbs;
    if (QDir::isAbsolutePath(chosen)) {
        chosenAbs = canonicalOrClean(chosen);
        const QString relative =
            QString::fromStdString(paths.toRelativeAssetPath(pathFromQString(chosen)));
        if (!QDir::isAbsolutePath(relative)) chosenRel = normalizedKey(relative);
    } else {
        chosenRel = normalizedKey(chosen);
        const auto resolved = paths.resolveAsset(chosen.toStdString());
        if (!resolved.empty()) chosenAbs = canonicalOrClean(pathToQString(resolved));
    }

    // 1) Every `.csi` sprite-sheet project under the cocosstudio root.
    QVector<AtlasSourceMatch> candidates;
    if (QFileInfo(csdRoot).isDir()) {
        QDirIterator it(csdRoot, {QStringLiteral("*.csi")}, QDir::Files,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString csiPath = it.next();
            const QString plistRelative = plistRelativeForCsi(paths, csiPath);
            if (plistRelative.isEmpty()) continue;
            const QStringList keys = readCsiFrameKeys(csiPath);
            for (const QString& key : keys) {
                bool match = !chosenRel.isEmpty() && key == chosenRel;
                if (!match && !chosenAbs.isEmpty()) {
                    const auto entryAbs = paths.resolveAsset(key.toStdString());
                    match = !entryAbs.empty() &&
                            canonicalOrClean(pathToQString(entryAbs)) == chosenAbs;
                }
                if (match) {
                    candidates.append(AtlasSourceMatch{plistRelative, key});
                    break;
                }
            }
        }
    }

    if (!candidates.isEmpty()) {
        const QString preferred = normalizedKey(preferredPlist);
        // The atlas the node already references wins, then an atlas that has already
        // been exported, then a stable alphabetical order.
        std::sort(candidates.begin(), candidates.end(),
                  [&](const AtlasSourceMatch& a, const AtlasSourceMatch& b) {
                      const bool aPreferred = !preferred.isEmpty() && a.plistRelative == preferred;
                      const bool bPreferred = !preferred.isEmpty() && b.plistRelative == preferred;
                      if (aPreferred != bPreferred) return aPreferred;
                      const bool aExported = plistExists(paths, a.plistRelative);
                      const bool bExported = plistExists(paths, b.plistRelative);
                      if (aExported != bExported) return aExported;
                      return a.plistRelative < b.plistRelative;
                  });
        if (out) *out = candidates.first();
        return true;
    }

    // 2) The atlas this reference already points at (TexturePacker-only plists that
    // have no matching `.csi`). Exact frame key first, then a unique basename.
    const QString preferred = normalizedKey(preferredPlist);
    if (!preferred.isEmpty()) {
        const auto resolved = paths.resolveAsset(preferred.toStdString());
        if (!resolved.empty()) {
            const QStringList keys = plistFrameKeys(pathToQString(resolved));
            QString hit;
            if (!chosenRel.isEmpty() && keys.contains(chosenRel)) {
                hit = chosenRel;
            } else {
                // Fall back to a unique basename match for callers that only have an
                // absolute path outside the mounted roots.
                const QString base = QFileInfo(chosenRel.isEmpty() ? chosenAbs : chosenRel)
                                         .fileName();
                if (!base.isEmpty()) {
                    int matches = 0;
                    for (const QString& key : keys) {
                        if (QFileInfo(key).fileName() == base) {
                            hit = key;
                            ++matches;
                        }
                    }
                    if (matches != 1) hit.clear();
                }
            }
            if (!hit.isEmpty()) {
                if (out) *out = AtlasSourceMatch{preferred, hit};
                return true;
            }
        }
    }
    return false;
}

bool resourceSpecForImageFile(const core::WorkspacePaths& paths,
                              const QString& absoluteImagePath,
                              const QString& preferredPlist,
                              core::ResourceSpec* out) {
    if (out) *out = core::ResourceSpec{};
    const QString filePath = absoluteImagePath.trimmed();
    if (filePath.isEmpty() || !QFileInfo(filePath).isFile()) return false;

    const QString suffix = QFileInfo(filePath).suffix().toLower();
    const bool isImage = suffix == QLatin1String("png") || suffix == QLatin1String("jpg") ||
                         suffix == QLatin1String("jpeg");
    if (!isImage) return false;

    core::ResourceSpec spec;
    // A file a `.csi` packs into an atlas must be stored as a sub-image reference:
    // a loose path would make the exporter and runtime look for an unpublished
    // unpacked copy instead of the atlas.
    AtlasSourceMatch match;
    if (findAtlasSourceMatch(paths, filePath, preferredPlist, &match)) {
        spec.type = "MarkedSubImage";
        spec.path = match.frameKey.toStdString();
        spec.plist = match.plistRelative.toStdString();
    } else {
        const std::string relative =
            paths.toRelativeAssetPath(pathFromQString(filePath));
        // Files outside the mounted roots come back as an absolute path, which a
        // CSD reference must not store.
        if (relative.empty() || relative.rfind("..", 0) == 0 ||
            QDir::isAbsolutePath(QString::fromStdString(relative))) {
            return false;
        }
        spec.type = "Normal";
        spec.path = relative;
        spec.plist.clear();
    }
    if (out) *out = spec;
    return true;
}

} // namespace csdstudio::app
