#include "app/ResourceAudit.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QXmlStreamReader>
#include <algorithm>
#include <functional>
#include <utility>

#include "core/workspace/WorkspacePaths.h"

namespace csdstudio::app {

namespace {

struct ReferenceHit {
    QString path;
    QString plist;
    QString nodeName;
};

QString normalizeFrameKey(const QString& value) {
    QString out = value;
    out.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (out.startsWith(QLatin1Char('/'))) out.remove(0, 1);
    return out;
}

QString frameBasename(const QString& key) {
    const int slash = key.lastIndexOf(QLatin1Char('/'));
    return slash < 0 ? key : key.mid(slash + 1);
}

bool isResourceTag(const QString& tag) {
    return tag.endsWith(QLatin1String("FileData")) || tag == QLatin1String("FontResource") ||
           tag == QLatin1String("LabelBMFontFile_CNB") ||
           tag == QLatin1String("LabelAtlasFileImage_CNB") ||
           tag == QLatin1String("BackGroundData") ||
           tag == QLatin1String("ProgressBarData") || tag == QLatin1String("BallNormalData") ||
           tag == QLatin1String("BallPressedData") || tag == QLatin1String("BallDisabledData");
}

void forEachReference(const QString& filePath, const std::function<void(const ReferenceHit&)>& fn) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return;

    const bool isCsi = filePath.endsWith(QLatin1String(".csi"), Qt::CaseInsensitive);
    QXmlStreamReader xml(&file);
    QVector<QString> nodeStack;
    QString currentNode;

    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QString tag = xml.name().toString();
            QString pushed = currentNode;
            if (tag == QLatin1String("AbstractNodeData")) {
                const QString name = xml.attributes().value(QLatin1String("Name")).toString();
                if (!name.isEmpty()) pushed = name;
            }
            nodeStack.push_back(pushed);
            currentNode = pushed;

            if (isCsi) {
                if (tag == QLatin1String("FilePathData")) {
                    const QString path = xml.attributes().value(QLatin1String("Path")).toString();
                    if (!path.isEmpty()) fn({path, QString(), QString()});
                }
            } else if (isResourceTag(tag) &&
                       xml.attributes().hasAttribute(QLatin1String("Path"))) {
                // `Plist` is optional: SceneModel's readResource() treats a missing
                // attribute as an empty string, so requiring it would silently skip
                // plain image/font references written without it.
                ReferenceHit hit;
                hit.path = xml.attributes().value(QLatin1String("Path")).toString();
                hit.plist = xml.attributes().value(QLatin1String("Plist")).toString();
                hit.nodeName = currentNode;
                if (!hit.path.isEmpty()) fn(hit);
            }
        } else if (xml.isEndElement()) {
            if (!nodeStack.isEmpty()) nodeStack.pop_back();
            currentNode = nodeStack.isEmpty() ? QString() : nodeStack.last();
        }
    }
}

QStringList workspaceDocuments(const core::WorkspacePaths& paths, const QString& suffix) {
    QStringList result;
    if (paths.csdRoot().empty()) return result;
    QDirIterator it(QString::fromStdString(paths.csdRoot().string()), {suffix}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) result.append(it.next());
    result.sort(Qt::CaseInsensitive);
    return result;
}

struct PlistKeyInfo {
    bool ok = false;
    QSet<QString> frames;
    QString textureFileName;
};

PlistKeyInfo parsePlistKeys(const QString& absolutePath) {
    PlistKeyInfo info;
    QFile file(absolutePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return info;

    QXmlStreamReader xml(&file);
    QString topSection;
    QString propertyKey;
    int dictDepth = 0;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QString tag = xml.name().toString();
            if (tag == QLatin1String("dict")) {
                ++dictDepth;
            } else if (tag == QLatin1String("key")) {
                const QString key = xml.readElementText();
                if (dictDepth == 1) {
                    topSection = key;
                } else if (dictDepth == 2 && topSection == QLatin1String("frames")) {
                    info.frames.insert(normalizeFrameKey(key));
                } else if (topSection == QLatin1String("metadata")) {
                    propertyKey = key;
                }
            } else if (dictDepth == 2 && topSection == QLatin1String("metadata") &&
                       tag == QLatin1String("string")) {
                const QString value = xml.readElementText();
                if (propertyKey == QLatin1String("realTextureFileName") ||
                    (propertyKey == QLatin1String("textureFileName") &&
                     info.textureFileName.isEmpty())) {
                    info.textureFileName = value;
                }
            }
        } else if (xml.isEndElement() && xml.name() == QLatin1String("dict")) {
            --dictDepth;
        }
    }
    info.ok = !xml.hasError();
    return info;
}

QString canonicalOrClean(const QString& path) {
    const QString canonical = QFileInfo(path).canonicalFilePath();
    return canonical.isEmpty() ? QDir::cleanPath(path) : canonical;
}

} // namespace

QString resourceIssueKindLabel(ResourceIssueKind kind) {
    switch (kind) {
    case ResourceIssueKind::MissingFile: return QStringLiteral("缺失文件");
    case ResourceIssueKind::MissingSubCsd: return QStringLiteral("缺失 CSD");
    case ResourceIssueKind::MissingPlist: return QStringLiteral("缺失图集");
    case ResourceIssueKind::MissingFrame: return QStringLiteral("缺失子图");
    case ResourceIssueKind::MissingTexture: return QStringLiteral("缺失图集纹理");
    }
    return QStringLiteral("资源问题");
}

ResourceAuditResult auditWorkspaceResources(const core::WorkspacePaths& paths) {
    ResourceAuditResult result;
    if (paths.csdRoot().empty()) return result;

    QHash<QString, PlistKeyInfo> plistCache;
    QSet<QString> reportedTextures;
    QSet<QString> issueKeys;

    auto addIssue = [&result, &issueKeys](ResourceIssueKind kind, const QString& sourceFile,
                              const QString& nodeName, const QString& referencePath,
                              const QString& plistPath, QString message) {
        ResourceIssue issue;
        issue.kind = kind;
        issue.sourceFile = sourceFile;
        issue.nodeName = nodeName;
        issue.referencePath = referencePath;
        issue.plistPath = plistPath;
        issue.message = std::move(message);
        const QString key = QStringLiteral("%1|%2|%3|%4|%5|%6")
                                .arg(static_cast<int>(kind))
                                .arg(issue.sourceFile, issue.nodeName, issue.referencePath,
                                     issue.plistPath, issue.message);
        if (issueKeys.contains(key)) return;
        issueKeys.insert(key);
        result.issues.push_back(issue);
    };

    for (const QString& doc : workspaceDocuments(paths, QStringLiteral("*.csd"))) {
        ++result.scannedDocuments;
        forEachReference(doc, [&](const ReferenceHit& hit) {
            ++result.checkedReferences;
            if (hit.path.isEmpty()) return;

            const bool subCsd = hit.path.endsWith(QLatin1String(".csd"), Qt::CaseInsensitive);
            // Match AssetCache/runtime precedence: a directly resolvable file wins over the
            // atlas plist. Stale Plist attributes on plain images must not be reported.
            if (!paths.resolveAsset(hit.path.toStdString()).empty()) return;

            if (hit.plist.isEmpty()) {
                addIssue(subCsd ? ResourceIssueKind::MissingSubCsd : ResourceIssueKind::MissingFile,
                         doc, hit.nodeName, hit.path, QString(),
                         subCsd ? QStringLiteral("引用的 CSD 不存在：%1").arg(hit.path)
                                : QStringLiteral("引用的文件不存在：%1").arg(hit.path));
                return;
            }

            const auto plistResolved = paths.resolveAsset(hit.plist.toStdString());
            if (plistResolved.empty()) {
                addIssue(ResourceIssueKind::MissingPlist, doc, hit.nodeName, hit.path, hit.plist,
                         QStringLiteral("引用的图集 plist 不存在：%1").arg(hit.plist));
                return;
            }

            const QString plistAbs = QString::fromStdString(plistResolved.string());
            auto cacheIt = plistCache.find(plistAbs);
            if (cacheIt == plistCache.end()) {
                cacheIt = plistCache.insert(plistAbs, parsePlistKeys(plistAbs));
            }
            const PlistKeyInfo& plistInfo = cacheIt.value();
            if (!plistInfo.ok) {
                addIssue(ResourceIssueKind::MissingPlist, doc, hit.nodeName, hit.path, hit.plist,
                         QStringLiteral("图集 plist 无法解析：%1").arg(hit.plist));
                return;
            }

            const QString key = normalizeFrameKey(hit.path);
            const bool frameFound = plistInfo.frames.contains(key) ||
                                    plistInfo.frames.contains(frameBasename(key));
            if (!frameFound) {
                addIssue(ResourceIssueKind::MissingFrame, doc, hit.nodeName, hit.path, hit.plist,
                         QStringLiteral("图集 %1 中找不到子图：%2").arg(hit.plist, hit.path));
            }

            if (!reportedTextures.contains(plistAbs)) {
                reportedTextures.insert(plistAbs);
                QString textureName = plistInfo.textureFileName;
                if (textureName.isEmpty()) {
                    textureName = QFileInfo(plistAbs).completeBaseName() + QStringLiteral(".png");
                }
                textureName.replace(QLatin1Char('\\'), QLatin1Char('/'));
                const QString textureAbs =
                    QDir(QFileInfo(plistAbs).absolutePath()).filePath(textureName);
                if (!QFileInfo::exists(textureAbs)) {
                    addIssue(ResourceIssueKind::MissingTexture, doc, hit.nodeName, hit.path,
                             hit.plist, QStringLiteral("图集纹理不存在：%1").arg(textureName));
                }
            }
        });
    }

    for (const QString& doc : workspaceDocuments(paths, QStringLiteral("*.csi"))) {
        ++result.scannedDocuments;
        forEachReference(doc, [&](const ReferenceHit& hit) {
            ++result.checkedReferences;
            if (hit.path.isEmpty()) return;
            if (paths.resolveAsset(hit.path.toStdString()).empty()) {
                addIssue(ResourceIssueKind::MissingFile, doc, QString(), hit.path, QString(),
                         QStringLiteral("图集源图不存在：%1").arg(hit.path));
            }
        });
    }

    return result;
}

QVector<ResourceReference> findReferencesTo(const core::WorkspacePaths& paths,
                                            const QString& absoluteTarget) {
    QVector<ResourceReference> result;
    if (absoluteTarget.isEmpty() || paths.csdRoot().empty()) return result;

    const QFileInfo targetInfo(absoluteTarget);
    const bool targetIsDir = targetInfo.isDir();
    const QString targetCanonical = canonicalOrClean(targetInfo.absoluteFilePath());
    const QString targetPrefix = targetCanonical + QLatin1Char('/');

    auto matchesTarget = [&](const std::string& relative) {
        if (relative.empty()) return false;
        const auto resolved = paths.resolveAsset(relative);
        if (resolved.empty()) return false;
        const QString canonical = canonicalOrClean(QString::fromStdString(resolved.string()));
        return targetIsDir ? (canonical == targetCanonical || canonical.startsWith(targetPrefix))
                           : canonical == targetCanonical;
    };

    QStringList docs = workspaceDocuments(paths, QStringLiteral("*.csd"));
    docs += workspaceDocuments(paths, QStringLiteral("*.csi"));
    for (const QString& doc : docs) {
        if (canonicalOrClean(doc) == targetCanonical) continue;
        QSet<QString> seen;
        forEachReference(doc, [&](const ReferenceHit& hit) {
            if (hit.path.isEmpty()) return;
            // Same precedence as auditWorkspaceResources/AssetCache: a directly
            // resolvable file wins over the plist, so a stale Plist attribute on a
            // plain image must not block renaming/deleting that plist.
            const bool directResolved = !paths.resolveAsset(hit.path.toStdString()).empty();
            const bool dependsOnTarget =
                matchesTarget(hit.path.toStdString()) ||
                (!directResolved && !hit.plist.isEmpty() &&
                 matchesTarget(hit.plist.toStdString()));
            if (!dependsOnTarget) return;
            const QString key = hit.nodeName + QLatin1Char('|') + hit.path;
            if (seen.contains(key)) return;
            seen.insert(key);
            result.push_back({doc, hit.nodeName, hit.path});
        });
    }
    return result;
}

QStringList collectReferencedAssets(const core::WorkspacePaths& paths) {
    QStringList result;
    if (paths.csdRoot().empty()) return result;

    QSet<QString> seen;
    auto addAsset = [&](const QString& relative) {
        QString normalized = relative;
        normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
        while (normalized.startsWith(QLatin1Char('/'))) normalized.remove(0, 1);
        if (normalized.isEmpty() || seen.contains(normalized)) return;
        if (normalized.endsWith(QLatin1String(".csd"), Qt::CaseInsensitive)) return; // exported to .csb
        if (paths.resolveAsset(normalized.toStdString()).empty()) return;
        seen.insert(normalized);
        result.push_back(normalized);
    };

    for (const QString& doc : workspaceDocuments(paths, QStringLiteral("*.csd"))) {
        forEachReference(doc, [&](const ReferenceHit& hit) {
            if (hit.path.isEmpty()) return;
            const bool directResolved = !paths.resolveAsset(hit.path.toStdString()).empty();
            if (directResolved) {
                addAsset(hit.path);
                return;
            }
            if (hit.plist.isEmpty()) return;
            addAsset(hit.plist);
            const auto plistResolved = paths.resolveAsset(hit.plist.toStdString());
            if (plistResolved.empty()) return;
            const QString plistAbs = QString::fromStdString(plistResolved.string());
            const PlistKeyInfo info = parsePlistKeys(plistAbs);
            QString textureName = info.textureFileName;
            if (textureName.isEmpty()) {
                textureName = QFileInfo(plistAbs).completeBaseName() + QStringLiteral(".png");
            }
            textureName.replace(QLatin1Char('\\'), QLatin1Char('/'));
            const QString textureRel =
                QDir(QFileInfo(hit.plist).path()).filePath(textureName);
            addAsset(QDir::cleanPath(textureRel));
        });
    }

    for (const QString& doc : workspaceDocuments(paths, QStringLiteral("*.csi"))) {
        forEachReference(doc, [&](const ReferenceHit& hit) { addAsset(hit.path); });
    }

    result.sort(Qt::CaseInsensitive);
    return result;
}

QStringList collectAtlasSourceFiles(const QString& csdRootPath) {
    QStringList result;
    if (csdRootPath.isEmpty()) return result;
    const QDir root(csdRootPath);
    if (!root.exists()) return result;

    QSet<QString> seen;
    QDirIterator it(csdRootPath, {QStringLiteral("*.csi")}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        QFile file(it.next());
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
        QXmlStreamReader xml(&file);
        while (!xml.atEnd()) {
            xml.readNext();
            if (!xml.isStartElement() || xml.name() != QLatin1String("FilePathData")) continue;
            const QString rel = xml.attributes().value(QLatin1String("Path")).toString();
            if (rel.isEmpty()) continue;
            const QString abs =
                QDir::isAbsolutePath(rel) ? rel : root.absoluteFilePath(rel);
            const QString key = canonicalOrClean(abs);
            if (seen.contains(key)) continue;
            seen.insert(key);
            result.push_back(key);
        }
    }
    result.sort(Qt::CaseInsensitive);
    return result;
}

} // namespace csdstudio::app
