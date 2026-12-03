// Spine 3.x preview runtime: loader (JSON + atlas + rotation/trim) and canvas
// pose evaluation (bones, skins, regions, meshes, loop / one-shot).

#include <QGuiApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <cassert>
#include <cmath>
#include <cstdio>

#include "renderer/SpineSystem.h"

using namespace csdstudio::renderer;

namespace {

void writeFile(const QString& path, const QByteArray& data) {
    QFile file(path);
    assert(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    assert(file.write(data) == data.size());
}

QImage makePageImage() {
    QImage page(64, 64, QImage::Format_ARGB32_Premultiplied);
    page.fill(Qt::transparent);
    {
        QPainter p(&page);
        p.fillRect(QRect(0, 0, 4, 2), QColor(255, 0, 0, 255));   // red
        p.fillRect(QRect(8, 0, 4, 2), QColor(0, 0, 255, 255));   // blue

        // A 4x2 image with a red left half and blue right half, packed rotated
        // 90 degrees counter-clockwise at (16, 0) to exercise atlas rotation
        // recovery (Spine's "rotate: true" packer convention).
        QImage original(4, 2, QImage::Format_ARGB32_Premultiplied);
        original.fill(Qt::transparent);
        {
            QPainter op(&original);
            op.fillRect(QRect(0, 0, 2, 2), QColor(255, 0, 0, 255));
            op.fillRect(QRect(2, 0, 2, 2), QColor(0, 0, 255, 255));
        }
        const QImage packed = original.transformed(QTransform().rotate(-90));
        assert(packed.width() == 2 && packed.height() == 4);
        p.drawImage(QPoint(16, 0), packed);
    }
    return page;
}

const char* kSkeletonJson = R"json({
  "skeleton": { "width": 100, "height": 100, "spine": "3.6.53" },
  "bones": [
    { "name": "root" },
    { "name": "child", "parent": "root", "x": 10, "y": 0 }
  ],
  "slots": [
    { "name": "slotA", "bone": "child", "attachment": "r" },
    { "name": "meshSlot", "bone": "child", "attachment": "quad" },
    { "name": "weightedSlot", "bone": "child", "attachment": "wquad" }
  ],
  "skins": {
    "default": {
      "slotA": {
        "r": { "type": "region", "x": 4, "y": 0, "width": 4, "height": 2, "path": "red" }
      },
      "meshSlot": {
        "quad": { "type": "mesh", "width": 4, "height": 2,
                  "uvs": [0, 0, 1, 0, 1, 1, 0, 1],
                  "triangles": [0, 1, 2, 2, 3, 0],
                  "vertices": [-2, -21, 2, -21, 2, -19, -2, -19],
                  "path": "red" }
      },
      "weightedSlot": {
        "wquad": { "type": "mesh", "width": 4, "height": 2,
                   "uvs": [0, 0, 1, 0, 1, 1, 0, 1],
                   "triangles": [0, 1, 2, 2, 3, 0],
                   "path": "red",
                   "vertices": [1, 0, -2, -41, 1,
                                1, 0, 2, -41, 1,
                                1, 0, 2, -39, 1,
                                1, 0, -2, -39, 1] }
      }
    },
    "alt": {
      "slotA": {
        "r": { "type": "region", "x": 4, "y": 0, "width": 4, "height": 2, "path": "blue" }
      }
    }
  },
  "animations": {
    "move": {
      "bones": {
        "child": { "rotate": [ { "time": 0, "angle": 0 },
                               { "time": 1, "angle": 90 } ] }
      },
      "events": [
        { "time": 0.75, "name": "hit", "int": 3, "float": 1.5,
          "string": "go", "volume": 0.5 },
        { "time": 0.25, "name": "half" }
      ]
    }
  }
})json";

const char* kAtlas = "page.png\n"
                     "  size: 64,64\n"
                     "  format: RGBA8888\n"
                     "  filter: Linear,Linear\n"
                     "  repeat: none\n"
                     "red\n"
                     "  rotate: false\n"
                     "  xy: 0, 0\n"
                     "  size: 4, 2\n"
                     "  orig: 4, 2\n"
                     "  offset: 0, 0\n"
                     "  index: -1\n"
                     "blue\n"
                     "  rotate: false\n"
                     "  xy: 8, 0\n"
                     "  size: 4, 2\n"
                     "  orig: 4, 2\n"
                     "  offset: 0, 0\n"
                     "  index: -1\n"
                     "rotred\n"
                     "  rotate: true\n"
                     "  xy: 16, 0\n"
                     "  size: 4, 2\n"
                     "  orig: 4, 2\n"
                     "  offset: 0, 0\n"
                     "  index: -1\n";

bool isNear(const QImage& image, int x, int y, const QColor& expected, int tolerance = 16) {
    if (x < 0 || y < 0 || x >= image.width() || y >= image.height()) return false;
    const QColor actual = image.pixelColor(x, y);
    return actual.alpha() > 128 && std::abs(actual.red() - expected.red()) <= tolerance &&
           std::abs(actual.green() - expected.green()) <= tolerance &&
           std::abs(actual.blue() - expected.blue()) <= tolerance;
}

QImage renderFrame(const SpineSkeleton& skeleton,
                   const QString& skin,
                   double elapsed,
                   bool loop,
                   SpineRenderResult* resultOut = nullptr) {
    QImage image(200, 200, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.translate(50.0, 150.0);
    painter.scale(1.0, -1.0);
    SpineRenderOptions options;
    options.animation = QStringLiteral("move");
    options.skin = skin;
    options.loop = loop;
    options.elapsedSeconds = elapsed;
    const SpineRenderResult result = renderSpine(painter, skeleton, options);
    if (resultOut) *resultOut = result;
    return image;
}

void testLoaderAndAtlas(const QString& jsonPath) {
    QString error;
    auto skeleton = loadSpineSkeleton(jsonPath, &error);
    assert(skeleton != nullptr);
    assert(error.isEmpty());
    assert(skeleton->loaded);
    assert(skeleton->version == QLatin1String("3.6.53"));
    assert(skeleton->bones.size() == 2);
    assert(skeleton->slotList.size() == 3);
    assert(skeleton->skins.contains(QStringLiteral("default")));
    assert(skeleton->skins.contains(QStringLiteral("alt")));
    assert(skeleton->animationNames.contains(QStringLiteral("move")));
    assert(skeleton->firstAnimation() == QLatin1String("move"));

    // Animation events are parsed and sorted by time with their payload.
    const SpineAnimation* move = skeleton->animation(QStringLiteral("move"));
    assert(move != nullptr);
    assert(move->events.size() == 2);
    assert(move->events.at(0).name == QLatin1String("half"));
    assert(std::abs(move->events.at(0).time - 0.25) < 1e-9);
    assert(move->events.at(1).name == QLatin1String("hit"));
    assert(move->events.at(1).intValue == 3);
    assert(std::abs(move->events.at(1).floatValue - 1.5) < 1e-9);
    assert(move->events.at(1).stringValue == QLatin1String("go"));
    assert(std::abs(move->events.at(1).volume - 0.5) < 1e-9);

    const SpineAtlasRegion* red = skeleton->region(QStringLiteral("red"));
    assert(red != nullptr);
    assert(red->image.width() == 4 && red->image.height() == 2);
    assert(red->image.pixelColor(0, 0) == QColor(255, 0, 0, 255));

    const SpineAtlasRegion* rotred = skeleton->region(QStringLiteral("rotred"));
    assert(rotred != nullptr);
    assert(rotred->rotated);
    assert(rotred->image.width() == 4 && rotred->image.height() == 2);
    // The packed image was rotated 90 degrees counter-clockwise; after recovery
    // the left half must be red again and the right half blue.
    assert(rotred->image.pixelColor(0, 0) == QColor(255, 0, 0, 255));
    assert(rotred->image.pixelColor(3, 0) == QColor(0, 0, 255, 255));

    const SpineAttachment* regionAtt = skeleton->attachment(
        QStringLiteral("default"), QStringLiteral("slotA"), QStringLiteral("r"));
    assert(regionAtt != nullptr);
    assert(regionAtt->kind == SpineAttachment::Kind::Region);
    const SpineAttachment* altAtt = skeleton->attachment(
        QStringLiteral("alt"), QStringLiteral("slotA"), QStringLiteral("r"));
    assert(altAtt != nullptr);
    assert(altAtt->path == QLatin1String("blue"));

    const SpineAttachment* mesh = skeleton->attachment(
        QStringLiteral("default"), QStringLiteral("meshSlot"), QStringLiteral("quad"));
    assert(mesh != nullptr);
    assert(mesh->kind == SpineAttachment::Kind::Mesh);
    assert(mesh->meshVertices.size() == 4);
    assert(mesh->triangles.size() == 6);

    const SpineAttachment* weighted = skeleton->attachment(
        QStringLiteral("default"), QStringLiteral("weightedSlot"), QStringLiteral("wquad"));
    assert(weighted != nullptr);
    assert(weighted->kind == SpineAttachment::Kind::Mesh);
    assert(weighted->meshVertices.size() == 4);
    assert(weighted->meshVertices.at(0).influences.size() == 1);
    assert(weighted->meshVertices.at(0).influences.at(0).bone == 0);
    assert(std::abs(weighted->meshVertices.at(0).influences.at(0).weight - 1.0) < 1e-9);
}

void testRenderPose(const SpineSkeleton& skeleton) {
    // Setup pose: child bone sits at (10, 0); the red region is centered there.
    SpineRenderResult setupResult;
    QImage image = renderFrame(skeleton, QStringLiteral("default"), 0.0, false, &setupResult);
    assert(setupResult.drawnSlots == 3);
    // The attachment sits 4px to the right of the child bone at (10, 0).
    assert(isNear(image, 64, 150, QColor(255, 0, 0)));
    // Mesh quad is offset by -20 on the bone's Y axis (drawn above the region).
    assert(isNear(image, 60, 170, QColor(255, 0, 0)));
    // Weighted mesh vertices are bound to the root bone at (0,0); its quad is
    // drawn 40px below the child bone. Scan the area because the center pixel
    // lies exactly on a triangle diagonal.
    int weightedRed = 0;
    for (int yy = 186; yy <= 194; ++yy) {
        for (int xx = 44; xx <= 56; ++xx) {
            if (isNear(image, xx, yy, QColor(255, 0, 0))) ++weightedRed;
        }
    }
    assert(weightedRed > 2);

    // Another skin uses the blue atlas region.
    QImage altImage = renderFrame(skeleton, QStringLiteral("alt"), 0.0, false);
    assert(isNear(altImage, 64, 150, QColor(0, 0, 255)));

    // 45 degrees at half the animation: the attachment offset rotates with the
    // bone around the bone origin, moving to (10 + 4*cos45, 4*sin45).
    SpineRenderResult result;
    QImage rotated = renderFrame(skeleton, QStringLiteral("default"), 0.5, false, &result);
    const double rad = 45.0 * 3.14159265358979323846 / 180.0;
    const int x = 50 + qRound(10.0 + 4.0 * std::cos(rad));
    const int y = 150 - qRound(4.0 * std::sin(rad));
    assert(isNear(rotated, x, y, QColor(255, 0, 0)));
    assert(result.duration == 1.0);
    assert(result.animating);

    // One-shot: at the end the pose stays on the last key and the timer stops.
    SpineRenderResult ended;
    renderFrame(skeleton, QStringLiteral("default"), 2.0, false, &ended);
    assert(!ended.animating);

    // Looping wraps back to the same 0.5s pose and keeps animating.
    SpineRenderResult looped;
    QImage loopImage = renderFrame(skeleton, QStringLiteral("default"), 3.5, true, &looped);
    assert(isNear(loopImage, x, y, QColor(255, 0, 0)));
    assert(looped.animating);
}

void testReflectionsAndRotationWrap(const QString& jsonPath) {
    // Setup-pose negative scales must reflect only the requested bone. The
    // attachment offset makes the reflection observable in the rendered image.
    auto skeleton = loadSpineSkeleton(jsonPath);
    assert(skeleton);
    skeleton->bones[1].scaleX = -1.0;
    QImage reflected = renderFrame(*skeleton, QStringLiteral("default"), 0.0, false);
    assert(isNear(reflected, 56, 150, QColor(255, 0, 0)));
    assert(reflected.pixelColor(64, 150).alpha() == 0);

    // A reflected parent and reflected child cancel under normal inheritance.
    skeleton->bones[0].scaleX = -1.0;
    QImage inherited = renderFrame(*skeleton, QStringLiteral("default"), 0.0, false);
    assert(isNear(inherited, 44, 150, QColor(255, 0, 0)));

    QByteArray wrappedJson(kSkeletonJson);
    wrappedJson.replace("\"angle\": 0", "\"angle\": 170");
    wrappedJson.replace("\"angle\": 90", "\"angle\": -170");
    writeFile(jsonPath, wrappedJson);
    skeleton = loadSpineSkeleton(jsonPath);
    assert(skeleton);
    // 170 -> -170 must pass through 180, not through 0 (a backwards half-turn).
    QImage middle = renderFrame(*skeleton, QStringLiteral("default"), 0.5, false);
    assert(isNear(middle, 56, 150, QColor(255, 0, 0)));
    assert(middle.pixelColor(64, 150).alpha() == 0);

    QByteArray scaleJson(kSkeletonJson);
    const int begin = scaleJson.indexOf("\"rotate\": [");
    const int end = scaleJson.indexOf(']', begin);
    assert(begin >= 0 && end > begin);
    scaleJson.replace(begin, end - begin + 1,
                      "\"scale\": [{\"time\":0,\"x\":-1}, {\"time\":1}]");
    writeFile(jsonPath, scaleJson);
    skeleton = loadSpineSkeleton(jsonPath);
    assert(skeleton);
    const auto* animation = skeleton->animation(QStringLiteral("move"));
    assert(animation);
    const auto keys = animation->bones.value(QStringLiteral("child")).scale;
    assert(keys.size() == 2);
    assert(keys[0].x == -1.0 && keys[0].y == 1.0);
    assert(keys[1].x == 1.0 && keys[1].y == 1.0);
    QImage scaleFlip = renderFrame(*skeleton, QStringLiteral("default"), 0.0, false);
    assert(isNear(scaleFlip, 56, 150, QColor(255, 0, 0)));
    QImage restored = renderFrame(*skeleton, QStringLiteral("default"), 1.0, false);
    assert(isNear(restored, 64, 150, QColor(255, 0, 0)));
    writeFile(jsonPath, QByteArray(kSkeletonJson));
}

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);

    // Diagnostic mode: `test_spine_system <skeleton.json>` prints what the
    // loader found (handy when a real export is not previewing as expected).
    if (argc > 1) {
        QString error;
        auto skeleton = loadSpineSkeleton(QString::fromLocal8Bit(argv[1]), &error);
        if (!skeleton) {
            std::printf("load failed: %s\n", qPrintable(error));
            return 1;
        }
        std::printf("spine=%s bones=%d slots=%d skins=%d animations=%d regions=%d\n",
                    qPrintable(skeleton->version), static_cast<int>(skeleton->bones.size()),
                    static_cast<int>(skeleton->slotList.size()),
                    static_cast<int>(skeleton->skinNames.size()),
                    static_cast<int>(skeleton->animationNames.size()),
                    static_cast<int>(skeleton->regions.size()));
        for (const QString& name : skeleton->animationNames) {
            const SpineAnimation* animation = skeleton->animation(name);
            if (!animation) continue;
            std::printf("  %s duration=%.3f events=%d\n", qPrintable(name), animation->duration,
                        static_cast<int>(animation->events.size()));
            for (const SpineEvent& event : animation->events) {
                std::printf("    %.3f name=%s int=%d float=%.3f string=%s volume=%.3f\n",
                            event.time, qPrintable(event.name), event.intValue,
                            event.floatValue, qPrintable(event.stringValue), event.volume);
            }
        }
        return 0;
    }

    QTemporaryDir dir;
    assert(dir.isValid());

    const QString pagePath = dir.filePath(QStringLiteral("page.png"));
    assert(makePageImage().save(pagePath));

    const QString atlasPath = dir.filePath(QStringLiteral("hero.atlas"));
    writeFile(atlasPath, QByteArray(kAtlas));

    const QString jsonPath = dir.filePath(QStringLiteral("hero.json"));
    writeFile(jsonPath, QByteArray(kSkeletonJson));

    QString error;
    auto skeleton = loadSpineSkeleton(jsonPath, &error);
    assert(skeleton != nullptr);
    testLoaderAndAtlas(jsonPath);
    testRenderPose(*skeleton);
    testReflectionsAndRotationWrap(jsonPath);

    // Missing atlas must fail with a readable message instead of crashing.
    writeFile(dir.filePath(QStringLiteral("lonely.json")), QByteArray(kSkeletonJson));
    QString missingError;
    auto missing = loadSpineSkeleton(dir.filePath(QStringLiteral("lonely.json")), &missingError);
    assert(missing == nullptr);
    assert(!missingError.isEmpty());

    std::printf("[test_spine_system] all assertions passed\n");
    return 0;
}
