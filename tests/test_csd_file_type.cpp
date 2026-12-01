#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <cstdio>

#include "app/CsdFileType.h"

using namespace csdstudio::app;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::fprintf(stderr, "CHECK failed at %s:%d: %s\n", __FILE__, __LINE__,   \
                         #cond);                                                       \
            return 1;                                                                  \
        }                                                                              \
    } while (0)

namespace {

bool writeFile(const QString& path, const QByteArray& content) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    return file.write(content) == content.size();
}

QByteArray csdWithType(const QByteArray& type) {
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
           "<GameFile>\n"
           "  <PropertyGroup Name=\"demo\" Type=\"" + type +
           "\" ID=\"id\" Version=\"3.10.0.0\" />\n"
           "  <Content ctype=\"GameProjectContent\">\n"
           "    <Content>\n"
           "      <ObjectData Name=\"Node\" Tag=\"1\" ctype=\"GameNodeObjectData\">\n"
           "        <Size X=\"100.0000\" Y=\"100.0000\" />\n"
           "      </ObjectData>\n"
           "    </Content>\n"
           "  </Content>\n"
           "</GameFile>\n";
}

} // namespace

int main() {
    QTemporaryDir dir;
    CHECK(dir.isValid());
    const QString root = dir.path();

    const QString scenePath = root + QStringLiteral("/scene.csd");
    const QString layerPath = root + QStringLiteral("/layer.csd");
    const QString nodePath = root + QStringLiteral("/node.csd");
    CHECK(writeFile(scenePath, csdWithType("Scene")));
    CHECK(writeFile(layerPath, csdWithType("Layer")));
    CHECK(writeFile(nodePath, csdWithType("Node")));

    CHECK(readCsdFileType(scenePath) == CsdFileType::Scene);
    CHECK(readCsdFileType(layerPath) == CsdFileType::Layer);
    CHECK(readCsdFileType(nodePath) == CsdFileType::Node);

    CHECK(csdFileTypeName(CsdFileType::Scene) == QStringLiteral("Scene"));
    CHECK(csdFileTypeDisplayName(CsdFileType::Layer) == QStringLiteral("图层 (Layer)"));

    // The type attribute is matched case-insensitively (older exporters vary).
    const QString lowerPath = root + QStringLiteral("/lower.csd");
    CHECK(writeFile(lowerPath, csdWithType("scene")));
    CHECK(readCsdFileType(lowerPath) == CsdFileType::Scene);

    // A regular XML file without a PropertyGroup header has no usable type.
    const QString plainPath = root + QStringLiteral("/plain.csd");
    CHECK(writeFile(plainPath, QByteArray("<Root><Node Name=\"x\" /></Root>\n")));
    CHECK(readCsdFileType(plainPath) == CsdFileType::Unknown);

    // Missing files and bogus type values fall back to Unknown.
    CHECK(readCsdFileType(root + QStringLiteral("/missing.csd")) == CsdFileType::Unknown);
    const QString bogusPath = root + QStringLiteral("/bogus.csd");
    CHECK(writeFile(bogusPath, csdWithType("SpriteSheet")));
    CHECK(readCsdFileType(bogusPath) == CsdFileType::Unknown);

    std::printf("test_csd_file_type passed\n");
    return 0;
}
