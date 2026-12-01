#include "app/ResourceAudit.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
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
    // MarkedSubImage references name a frame inside `plist`; `path` is not a
    // standalone runtime file even when a packing source happens to exist.
    bool markedSubImage = false;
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
                hit.markedSubImage = xml.attributes().value(QLatin1String("Type")) ==
                                     QLatin1String("MarkedSubImage");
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

namespace {

QStringList collectAssetsForDocuments(const core::WorkspacePaths& paths,
                                      const QStringList& documents) {
    QStringList result;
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

    for (const QString& doc : documents) {
        const bool isCsi = doc.endsWith(QLatin1String(".csi"), Qt::CaseInsensitive);
        forEachReference(doc, [&](const ReferenceHit& hit) {
            if (hit.path.isEmpty()) return;
            // A .csi lists the loose images that get packed into its atlas; those
            // sources are build inputs, not runtime assets. The exported .plist and
            // texture are collected through the CSDs that reference them.
            if (isCsi) return;
            if (hit.markedSubImage && !hit.plist.isEmpty()) {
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
                return;
            }
            // Plain image/font/particle reference: export the file itself.
            addAsset(hit.path);
        });
    }

    result.sort(Qt::CaseInsensitive);
    return result;
}

} // namespace

QStringList collectReferencedAssets(const core::WorkspacePaths& paths) {
    if (paths.csdRoot().empty()) return {};
    QStringList documents = workspaceDocuments(paths, QStringLiteral("*.csd"));
    documents += workspaceDocuments(paths, QStringLiteral("*.csi"));
    return collectAssetsForDocuments(paths, documents);
}

QStringList collectDocumentAssets(const core::WorkspacePaths& paths,
                                  const QString& documentFile) {
    if (documentFile.isEmpty()) return {};
    return collectAssetsForDocuments(paths, {documentFile});
}

namespace {

QStringList collectAtlasPlistsForDocuments(const QStringList& documents) {
    QStringList result;
    QSet<QString> seen;
    for (const QString& doc : documents) {
        if (!doc.endsWith(QLatin1String(".csd"), Qt::CaseInsensitive)) continue;
        forEachReference(doc, [&](const ReferenceHit& hit) {
            if (!hit.markedSubImage || hit.plist.isEmpty()) return;
            QString normalized = hit.plist;
            normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
            while (normalized.startsWith(QLatin1Char('/'))) normalized.remove(0, 1);
            if (normalized.isEmpty() || seen.contains(normalized)) return;
            seen.insert(normalized);
            result.push_back(normalized);
        });
    }
    result.sort(Qt::CaseInsensitive);
    return result;
}

} // namespace

QStringList collectReferencedAtlasPlists(const core::WorkspacePaths& paths) {
    if (paths.csdRoot().empty()) return {};
    return collectAtlasPlistsForDocuments(workspaceDocuments(paths, QStringLiteral("*.csd")));
}

QStringList collectDocumentAtlasPlists(const core::WorkspacePaths& paths,
                                       const QString& documentFile) {
    Q_UNUSED(paths);
    if (documentFile.isEmpty()) return {};
    return collectAtlasPlistsForDocuments({documentFile});
}


AssetCopyResult copyAssetsToDirectory(const core::WorkspacePaths& paths,
                                      const QStringList& assets,
                                      const QString& outDir) {
    AssetCopyResult result;
    QSet<QString> visited;

    auto canonicalOrClean = [](const QString& p) {
        const QString canonical = QFileInfo(p).canonicalFilePath();
        return canonical.isEmpty() ? QFileInfo(p).absoluteFilePath() : canonical;
    };
    auto copyAsset = [&](const QString& relative) {
        // An atlas texture can appear both in the asset list and as a plist
        // dependency; count each destination only once.
        const QString key = QDir::cleanPath(relative);
        if (visited.contains(key)) return;
        visited.insert(key);
        const std::string src = paths.resolveAsset(relative.toStdString()).string();
        if (src.empty()) {
            result.errors << QStringLiteral("源文件缺失：%1").arg(relative);
            return;
        }
        const QString srcPath = QString::fromStdString(src);
        const QString dstPath = QDir(outDir).filePath(QDir::cleanPath(relative));
        const QFileInfo srcInfo(srcPath);
        const QFileInfo dstInfo(dstPath);
        if (dstInfo.exists() && canonicalOrClean(srcPath) == canonicalOrClean(dstPath)) {
            ++result.skipped;
            return;
        }
        if (dstInfo.exists() && dstInfo.size() == srcInfo.size() &&
            dstInfo.lastModified() >= srcInfo.lastModified()) {
            ++result.skipped;
            return;
        }
        QDir().mkpath(dstInfo.absolutePath());
        if (dstInfo.exists() && !QFile::remove(dstPath)) {
            result.errors << QStringLiteral("无法覆盖：%1").arg(relative);
            return;
        }
        if (QFile::copy(srcPath, dstPath)) {
            ++result.copied;
        } else {
            result.errors << QStringLiteral("复制失败：%1").arg(relative);
        }
    };

    for (const QString& relative : assets) {
        copyAsset(relative);
        // Atlas plists and BMFonts reference a texture/page file that is not named
        // in the CSD itself; read the source copy so a skipped destination still
        // resolves its dependency.
        const QString sourcePath =
            QString::fromStdString(paths.resolveAsset(relative.toStdString()).string());
        if (sourcePath.isEmpty()) continue;
        if (relative.endsWith(QLatin1String(".plist"), Qt::CaseInsensitive)) {
            QFile plist(sourcePath);
            if (plist.open(QIODevice::ReadOnly | QIODevice::Text)) {
                const QString text = QString::fromUtf8(plist.readAll());
                static const QRegularExpression textureRe(
                    QStringLiteral("<key>(?:realTextureFileName|textureFileName)</key>\\s*"
                                   "<string>([^<]+)</string>"));
                if (const auto m = textureRe.match(text); m.hasMatch()) {
                    QString texture = m.captured(1);
                    texture.replace(QLatin1Char('\\'), QLatin1Char('/'));
                    copyAsset(QDir(QFileInfo(relative).path()).filePath(texture));
                }
            }
        } else if (relative.endsWith(QLatin1String(".fnt"), Qt::CaseInsensitive)) {
            QFile fnt(sourcePath);
            if (fnt.open(QIODevice::ReadOnly | QIODevice::Text)) {
                const QString text = QString::fromUtf8(fnt.readAll());
                static const QRegularExpression pageRe(
                    QStringLiteral("file=\"([^\"]+)\""));
                if (const auto m = pageRe.match(text); m.hasMatch()) {
                    copyAsset(QDir(QFileInfo(relative).path()).filePath(m.captured(1)));
                }
            }
        }
    }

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
