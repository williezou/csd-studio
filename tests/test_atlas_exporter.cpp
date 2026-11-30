#include "app/atlas/AtlasExporter.h"
#include "app/atlas/SpriteSheetDocument.h"
#include "core/scene/SceneModel.h"
#include "core/workspace/WorkspacePaths.h"
#include "renderer/AssetCache.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>

using csdstudio::app::AtlasExportResult;
using csdstudio::app::SpriteSheetDocument;
using csdstudio::app::exportAtlas;

namespace {

bool expect(bool condition, const char* message) {
    if (!condition) qCritical().noquote() << "FAILED:" << message;
    return condition;
}

bool writeFile(const QString& path, const QString& text) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    return file.write(text.toUtf8()) == text.toUtf8().size();
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);

    QTemporaryDir tempDir;
    if (!expect(tempDir.isValid(), "temporary directory")) return 1;
    const QDir workspace(tempDir.path());
    const QString csdRoot = workspace.filePath(QStringLiteral("cocosstudio"));
    const QString resRoot = workspace.filePath(QStringLiteral("res"));
    if (!expect(QDir().mkpath(csdRoot + QStringLiteral("/ui")), "create cocosstudio dir")) return 1;
    if (!expect(QDir().mkpath(resRoot), "create res dir")) return 1;

    QImage source(64, 32, QImage::Format_ARGB32_Premultiplied);
    source.fill(Qt::transparent);
    {
        QPainter painter(&source);
        painter.fillRect(QRect(8, 4, 32, 20), QColor(220, 40, 40));
    }
    const QString imagePath = csdRoot + QStringLiteral("/ui/a.png");
    if (!expect(source.save(imagePath, "PNG"), "write source png")) return 1;

    const QString csiPath = csdRoot + QStringLiteral("/ui/atlas.csi");
    const QString csiXml = QStringLiteral(
        "<PlistInfoProjectFile>\n"
        "  <PropertyGroup Name=\"Atlas\" Type=\"Plist\" ID=\"atlas-id\" Version=\"3.10.0.0\" />\n"
        "  <Content ExportType=\"Png\" SortAlgorithm=\"MaxRects\" PicturePadding=\"0\" "
        "AllowRotation=\"False\" AllowAnySize=\"False\" AllowTrim=\"True\" "
        "ctype=\"PlistInfoData\">\n"
        "    <ImageFiles>\n"
        "      <FilePathData Path=\"ui/a.png\" />\n"
        "    </ImageFiles>\n"
        "    <MaxSize Width=\"128\" Height=\"128\" />\n"
        "  </Content>\n"
        "</PlistInfoProjectFile>\n");
    if (!expect(writeFile(csiPath, csiXml), "write csi")) return 1;

    SpriteSheetDocument document;
    QString error;
    if (!expect(document.loadFromFile(csiPath, &error), "load csi")) {
        qCritical().noquote() << error;
        return 1;
    }
    if (!expect(document.properties().maxWidth == 128 && document.properties().maxHeight == 128,
                "square document size")) {
        return 1;
    }

    const csdstudio::core::WorkspacePaths paths(tempDir.path().toStdString());
    if (!expect(QFileInfo(QString::fromStdString(paths.csdRoot().string())).canonicalFilePath() ==
                    QFileInfo(csdRoot).canonicalFilePath(),
                "workspace csd root")) {
        return 1;
    }

    const AtlasExportResult result = exportAtlas(document, paths, false);
    if (!expect(result.ok, "export atlas")) {
        qCritical().noquote() << result.error;
        return 1;
    }
    if (!expect(result.side == 128 && result.spriteCount == 1, "export summary")) return 1;
    const QString expectedTexture = QFileInfo(resRoot + QStringLiteral("/ui/atlas.png"))
                                        .canonicalFilePath();
    const QString expectedPlist = QFileInfo(resRoot + QStringLiteral("/ui/atlas.plist"))
                                      .canonicalFilePath();
    if (!expect(result.texturePath == expectedTexture, "texture output path")) {
        return 1;
    }
    if (!expect(result.plistPath == expectedPlist, "plist output path")) {
        return 1;
    }
    if (!expect(!exportAtlas(document, paths, false).ok, "refuse overwrite")) return 1;

    QImage texture(result.texturePath);
    if (!expect(!texture.isNull(), "read generated texture")) return 1;
    if (!expect(texture.size() == QSize(128, 128), "texture is square 128")) return 1;
    const QColor packedPixel = texture.pixelColor(0, 0);
    if (!expect(packedPixel.alpha() > 0 && packedPixel.red() > packedPixel.green(),
                "trimmed sprite at atlas origin")) {
        return 1;
    }
    if (!expect(texture.pixelColor(120, 120).alpha() == 0, "unused atlas area transparent")) {
        return 1;
    }

    QFile plistFile(result.plistPath);
    if (!expect(plistFile.open(QIODevice::ReadOnly), "read plist")) return 1;
    const QString plist = QString::fromUtf8(plistFile.readAll());
    if (!expect(plist.contains(QStringLiteral("<key>ui/a.png</key>")), "frame key")) return 1;
    if (!expect(plist.contains(QStringLiteral("<string>{{0,0},{32,20}}</string>")),
                "trimmed frame rect")) {
        return 1;
    }
    if (!expect(plist.contains(QStringLiteral("<string>{-8,2}</string>")),
                "trim offset")) {
        return 1;
    }
    if (!expect(plist.contains(QStringLiteral("<string>{64,32}</string>")),
                "source size")) {
        return 1;
    }
    if (!expect(plist.contains(QStringLiteral("<string>{128,128}</string>")),
                "square metadata size")) {
        return 1;
    }

    // Remove the loose source image so AssetCache must reconstruct the sprite
    // through the generated plist (validates frame/offset/sourceSize).
    if (!expect(QFile::remove(imagePath), "remove loose source image")) return 1;
    csdstudio::renderer::AssetCache cache(paths);
    csdstudio::core::ResourceSpec spec;
    spec.type = "PlistSubImage";
    spec.path = "ui/a.png";
    spec.plist = "ui/atlas.plist";
    const QImage reconstructed = cache.getSpriteImage(spec);
    if (!expect(reconstructed.size() == QSize(64, 32), "plist reconstruction size")) return 1;
    if (!expect(reconstructed.pixelColor(8, 8).alpha() > 0, "plist reconstruction content")) {
        return 1;
    }
    if (!expect(reconstructed.pixelColor(0, 0).alpha() == 0,
                "plist reconstruction trim padding")) {
        return 1;
    }

    // Rotation round-trip: 100x100 + 100x20 in a 128 square forces the thin
    // sprite to use the rotated right-hand free rect.
    const QString rotationDir = csdRoot + QStringLiteral("/ui2");
    if (!expect(QDir().mkpath(rotationDir), "create rotation dir")) return 1;
    QImage wide(100, 100, QImage::Format_ARGB32_Premultiplied);
    wide.fill(QColor(30, 200, 60));
    QImage thin(100, 20, QImage::Format_ARGB32_Premultiplied);
    thin.fill(QColor(220, 180, 40));
    if (!expect(wide.save(rotationDir + QStringLiteral("/wide.png"), "PNG"), "write wide png")) {
        return 1;
    }
    if (!expect(thin.save(rotationDir + QStringLiteral("/thin.png"), "PNG"), "write thin png")) {
        return 1;
    }

    const QString rotationCsi = rotationDir + QStringLiteral("/rot.csi");
    const QString rotationXml = QStringLiteral(
        "<PlistInfoProjectFile>\n"
        "  <PropertyGroup Name=\"Rot\" Type=\"Plist\" ID=\"rot-id\" Version=\"3.10.0.0\" />\n"
        "  <Content ExportType=\"Png\" SortAlgorithm=\"MaxRects\" PicturePadding=\"0\" "
        "AllowRotation=\"True\" AllowAnySize=\"False\" AllowTrim=\"False\" "
        "ctype=\"PlistInfoData\">\n"
        "    <ImageFiles>\n"
        "      <FilePathData Path=\"ui2/wide.png\" />\n"
        "      <FilePathData Path=\"ui2/thin.png\" />\n"
        "    </ImageFiles>\n"
        "    <MaxSize Width=\"128\" Height=\"128\" />\n"
        "  </Content>\n"
        "</PlistInfoProjectFile>\n");
    if (!expect(writeFile(rotationCsi, rotationXml), "write rotation csi")) return 1;

    SpriteSheetDocument rotationDocument;
    if (!expect(rotationDocument.loadFromFile(rotationCsi, &error), "load rotation csi")) return 1;
    const AtlasExportResult rotationResult = exportAtlas(rotationDocument, paths, false);
    if (!expect(rotationResult.ok, "export rotated atlas")) {
        qCritical().noquote() << rotationResult.error;
        return 1;
    }
    QFile rotationPlistFile(rotationResult.plistPath);
    if (!expect(rotationPlistFile.open(QIODevice::ReadOnly), "read rotation plist")) return 1;
    const QString rotationPlist = QString::fromUtf8(rotationPlistFile.readAll());
    if (!expect(rotationPlist.contains(QStringLiteral("<true />")), "rotation flag")) return 1;
    if (!expect(QFile::remove(rotationDir + QStringLiteral("/wide.png")), "remove wide png")) {
        return 1;
    }
    if (!expect(QFile::remove(rotationDir + QStringLiteral("/thin.png")), "remove thin png")) {
        return 1;
    }

    csdstudio::renderer::AssetCache rotationCache(paths);
    csdstudio::core::ResourceSpec rotationSpec;
    rotationSpec.type = "PlistSubImage";
    rotationSpec.path = "ui2/thin.png";
    rotationSpec.plist = "ui2/rot.plist";
    const QImage rotatedThin = rotationCache.getSpriteImage(rotationSpec);
    if (!expect(rotatedThin.size() == QSize(100, 20), "rotated plist reconstruction size")) {
        return 1;
    }
    if (!expect(rotatedThin.pixelColor(50, 10).alpha() > 0,
                "rotated plist reconstruction content")) {
        return 1;
    }

    return 0;
}
