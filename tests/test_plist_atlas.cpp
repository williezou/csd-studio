#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QTransform>
#include <QFile>
#include <QTextStream>
#include <cstdio>

#include "renderer/PlistAtlas.h"

using namespace csdstudio::renderer;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::fprintf(stderr, "CHECK failed at %s:%d: %s\n", __FILE__, __LINE__,   \
                         #cond);                                                       \
            return 1;                                                                  \
        }                                                                              \
    } while (0)

namespace {

QImage makeRotatedTexture() {
    QImage texture(200, 200, QImage::Format_ARGB32_Premultiplied);
    texture.fill(Qt::transparent);

    // Unrotated frame: 100x50 solid red.
    QPainter p(&texture);
    p.fillRect(QRect(0, 0, 100, 50), Qt::red);

    // Rotated frame: original 40x20 (left half green, right half blue),
    // packed rotated +90 into a 20x40 area at (120, 10).
    QImage original(40, 20, QImage::Format_ARGB32_Premultiplied);
    original.fill(Qt::transparent);
    {
        QPainter op(&original);
        op.fillRect(QRect(0, 0, 20, 20), Qt::green);
        op.fillRect(QRect(20, 0, 20, 20), Qt::blue);
    }
    QTransform rotateCW;
    rotateCW.rotate(90.0);
    const QImage packed = original.transformed(rotateCW);
    p.drawImage(120, 10, packed);
    p.end();
    return texture;
}

bool writePlist(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    QTextStream out(&file);
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        << "<!DOCTYPE plist PUBLIC \"-//Apple Computer//DTD PLIST 1.0//EN\" "
           "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        << "<plist version=\"1.0\">\n"
        << "<dict>\n"
        << "  <key>frames</key>\n"
        << "  <dict>\n"
        << "    <key>atlas/solid.png</key>\n"
        << "    <dict>\n"
        << "      <key>frame</key><string>{{0,0},{100,50}}</string>\n"
        << "      <key>offset</key><string>{0,0}</string>\n"
        << "      <key>rotated</key><false/>\n"
        << "      <key>sourceSize</key><string>{100,50}</string>\n"
        << "    </dict>\n"
        << "    <key>atlas/rotated.png</key>\n"
        << "    <dict>\n"
        << "      <key>frame</key><string>{{120,10},{40,20}}</string>\n"
        << "      <key>offset</key><string>{0,0}</string>\n"
        << "      <key>rotated</key><true/>\n"
        << "      <key>sourceSize</key><string>{40,20}</string>\n"
        << "    </dict>\n"
        << "  </dict>\n"
        << "  <key>metadata</key>\n"
        << "  <dict>\n"
        << "    <key>format</key><integer>2</integer>\n"
        << "    <key>textureFileName</key><string>packed.png</string>\n"
        << "    <key>size</key><string>{200,200}</string>\n"
        << "  </dict>\n"
        << "</dict>\n"
        << "</plist>\n";
    return true;
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);

    QTemporaryDir dir;
    CHECK(dir.isValid());
    const QString texturePath = dir.filePath(QStringLiteral("packed.png"));
    CHECK(makeRotatedTexture().save(texturePath));
    const QString plistPath = dir.filePath(QStringLiteral("packed.plist"));
    CHECK(writePlist(plistPath));

    PlistAtlas atlas;
    QString error;
    CHECK(loadPlistAtlas(plistPath, &atlas, &error));
    CHECK(error.isEmpty());
    CHECK(atlas.frames.size() == 2);
    CHECK(atlas.textureFileName == QStringLiteral("packed.png"));
    CHECK(!atlas.image.isNull());
    CHECK(plistHasFrames(plistPath));

    const PlistFrame* solid = nullptr;
    const PlistFrame* rotated = nullptr;
    for (const PlistFrame& frame : atlas.frames) {
        if (frame.name == QStringLiteral("atlas/solid.png")) solid = &frame;
        if (frame.name == QStringLiteral("atlas/rotated.png")) rotated = &frame;
    }
    CHECK(solid && rotated);
    CHECK(solid->rect == QRect(0, 0, 100, 50));
    CHECK(!solid->rotated);
    CHECK(findPlistFrame(atlas, QStringLiteral("atlas/solid.png")) == solid);
    CHECK(findPlistFrame(atlas, QStringLiteral("\\atlas\\solid.png")) == solid);
    CHECK(findPlistFrame(atlas, QStringLiteral("missing.png")) == nullptr);

    const QImage solidImage = reconstructPlistFrame(atlas, *solid);
    CHECK(solidImage.size() == QSize(100, 50));
    CHECK(solidImage.pixelColor(10, 10) == QColor(Qt::red));

    CHECK(rotated->rotated);
    const QImage rotatedImage = reconstructPlistFrame(atlas, *rotated);
    CHECK(rotatedImage.size() == QSize(40, 20));
    CHECK(rotatedImage.pixelColor(5, 10) == QColor(Qt::green));
    CHECK(rotatedImage.pixelColor(35, 10) == QColor(Qt::blue));

    // Missing texture: frames still parse, image stays null.
    QFile::remove(texturePath);
    PlistAtlas missing;
    CHECK(loadPlistAtlas(plistPath, &missing, &error));
    CHECK(missing.image.isNull());
    CHECK(missing.frames.size() == 2);

    // A non-atlas plist has no top-level frames section.
    const QString configPath = dir.filePath(QStringLiteral("config.plist"));
    QFile config(configPath);
    CHECK(config.open(QIODevice::WriteOnly | QIODevice::Text));
    config.write(
        "<?xml version=\"1.0\"?><plist><dict><key>name</key><string>x</string></dict></plist>");
    config.close();
    CHECK(!plistHasFrames(configPath));

    // Broken plist reports an error and never exposes partially parsed frames.
    QFile broken(dir.filePath(QStringLiteral("broken.plist")));
    CHECK(broken.open(QIODevice::WriteOnly | QIODevice::Text));
    broken.write(
        "<?xml version=\"1.0\"?><plist><dict><key>frames</key><dict>"
        "<key>a.png</key><dict><key>frame</key><string>{{0,0},{4,4}}</string></dict>"
        "</dict><key>metadata</key>");
    broken.close();
    PlistAtlas bad;
    CHECK(!loadPlistAtlas(broken.fileName(), &bad, &error));
    CHECK(!error.isEmpty());
    CHECK(bad.frames.isEmpty());
    CHECK(bad.image.isNull());

    std::printf("test_plist_atlas passed\n");
    return 0;
}
