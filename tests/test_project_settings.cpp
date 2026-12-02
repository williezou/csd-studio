#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include <QByteArray>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QString>

#include "app/ProjectSettings.h"
#include "core/workspace/WorkspacePaths.h"

namespace fs = std::filesystem;
using namespace csdstudio::app;
using csdstudio::core::WorkspacePaths;

namespace {

void writeFile(const fs::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    assert(out.good());
    out << text;
}

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::string cfgText(const std::string& size,
                    const std::string& publishDir,
                    const std::string& customSerializer = {}) {
    std::string out = "<SolutionConfig Version=\"3.10.0.0\">\n"
                      "  <PublishDirectory Value=\"" + publishDir + "\" />\n"
                      "  <PublishType Value=\"Reference\" />\n"
                      "  <SolutionSize Value=\"" + size + "\" />\n"
                      "  <ResolutionName Value=\"iPhone 6\" />\n"
                      "  <DefaultSerializer Value=\"Serializer_FlatBuffers\" />\n";
    if (!customSerializer.empty()) {
        out += "  <CustomSerializer Value=\"" + customSerializer + "\" />\n";
    }
    out += "</SolutionConfig>\n";
    return out;
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("CSDStudioTest"));
    app.setApplicationName(QStringLiteral("CSDStudioTest"));

    const fs::path root =
        fs::temp_directory_path() /
        ("csdstudio_settings_" + std::to_string(
                                     std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root / "cocosstudio");
    // WorkspacePaths canonicalizes every path it exposes (on macOS /var is a symlink to
    // /private/var), so expected cfg paths must be canonical too.
    const fs::path rootCanon = fs::weakly_canonical(root);
    const fs::path projectDir = root;
    const fs::path cfgA = rootCanon / "alpha.cfg";
    const fs::path cfgB = rootCanon / "beta.cfg";
    writeFile(cfgA, cfgText("1334 * 750", "res/"));
    writeFile(cfgB, cfgText("960 * 640", "res1/", "Serializer_Json"));
    writeFile(projectDir / "alpha.ccs", "<Solution />");
    writeFile(projectDir / "beta.ccs", "<Solution />");

    // Isolate QSettings from the user's real configuration.
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                       QString::fromStdString((root / "settings").u8string()));

    WorkspacePaths paths(projectDir);
    assert(paths.csdRoot() == fs::weakly_canonical(root / "cocosstudio"));

    const QStringList cfgs = listProjectCfgFiles(paths);
    assert(cfgs.size() == 2);
    assert(QFileInfo(cfgs.front()).fileName() == QStringLiteral("alpha.cfg"));

    const ProjectSettings directA =
        readProjectCfg(QString::fromStdString(cfgA.u8string()));
    assert(directA.exportFormat == ExportFormat::Csb);

    const ProjectSettings direct =
        readProjectCfg(QString::fromStdString(cfgB.u8string()));
    assert(direct.designResolution == QSize(960, 640));
    assert(direct.publishDirectory == QStringLiteral("res1/"));
    assert(direct.exportFormat == ExportFormat::Json);

    // Detection prefers the solution whose .ccs was modified most recently.
    const auto future = fs::file_time_type::clock::now() + std::chrono::hours(1);
    fs::last_write_time(projectDir / "beta.ccs", future);
    ProjectSettings loaded = loadProjectSettings(paths);
    assert(loaded.cfgPath == QString::fromStdString(cfgB.generic_u8string()));
    assert(loaded.exportFormat == ExportFormat::Json);

    // Writing patches SolutionSize, PublishDirectory and CustomSerializer while preserving the rest.
    loaded.designResolution = QSize(1920, 1080);
    loaded.publishDirectory = QStringLiteral("build/res/");
    loaded.exportFormat = ExportFormat::Csb;
    QString error;
    assert(saveProjectSettings(paths, loaded, true, &error));
    assert(error.isEmpty());
    const std::string patched = readFile(cfgB);
    assert(patched.find("<SolutionSize Value=\"1920 * 1080\" />") != std::string::npos);
    assert(patched.find("<PublishDirectory Value=\"build/res/\" />") != std::string::npos);
    assert(patched.find("<CustomSerializer Value=\"\" />") != std::string::npos);
    assert(patched.find("<ResolutionName Value=\"iPhone 6\" />") != std::string::npos);

    // The chosen .cfg and values round-trip through QSettings.
    const ProjectSettings reloaded = loadProjectSettings(paths);
    assert(reloaded.cfgPath == QString::fromStdString(cfgB.generic_u8string()));
    assert(reloaded.designResolution == QSize(1920, 1080));
    assert(reloaded.publishDirectory == QStringLiteral("build/res/"));
    assert(reloaded.exportFormat == ExportFormat::Csb);
    assert(resolvePublishDirectory(paths, reloaded) ==
           QString::fromStdString(fs::weakly_canonical(root / "build" / "res").generic_u8string()));

    // Switching back to JSON inserts/updates CustomSerializer in cfgA as well.
    ProjectSettings jsonCfgA = readProjectCfg(QString::fromStdString(cfgA.u8string()));
    jsonCfgA.exportFormat = ExportFormat::Json;
    assert(saveProjectSettings(paths, jsonCfgA, true, &error));
    assert(readFile(cfgA).find("<CustomSerializer Value=\"Serializer_Json\" />") !=
           std::string::npos);
    assert(loadProjectSettings(paths).exportFormat == ExportFormat::Json);

    // Configs without a matching .ccs still parse and list.
    assert(readProjectCfg(QString::fromStdString((projectDir / "missing.cfg").u8string()))
               .designResolution == QSize(1334, 750));

    std::error_code ec;
    fs::remove_all(root, ec);
    std::cout << "[test_project_settings] All tests passed!" << std::endl;
    return 0;
}
