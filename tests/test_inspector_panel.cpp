#include <QApplication>
#include <QDoubleSpinBox>
#include <QImage>
#include <QLineEdit>
#include <QTemporaryDir>
#include <cassert>

#include "app/EditorDocument.h"
#include "app/PathUtils.h"
#include "app/panels/InspectorPanel.h"
#include "core/workspace/WorkspacePaths.h"
#include "renderer/AssetCache.h"

using namespace csdstudio;

static void replaceImage(const core::WorkspacePaths& paths, const QString& replacement,
                         float oldWidth, float oldHeight) {
    app::EditorDocument doc;
    assert(doc.session().loadFromString(R"(<GameProjectFile>
  <Content ctype="GameProjectContent"><Content>
    <ObjectData Name="Root" ctype="GameNodeObjectData">
      <Children><AbstractNodeData Name="Sprite" ActionTag="1" ctype="SpriteObjectData">
        <Size X="100" Y="100" />
        <Scale ScaleX="2" ScaleY="2" />
        <FileData Type="Normal" Path="old.png" Plist="" />
      </AbstractNodeData></Children>
    </ObjectData>
  </Content></Content>
</GameProjectFile>)"));
    doc.session().setNodeSize({0}, oldWidth, oldHeight);
    doc.setSelection({0});
    renderer::AssetCache cache(paths);
    app::InspectorPanel panel(paths, &cache);
    panel.setDocument(&doc);
    QLineEdit* resourceEdit = nullptr;
    for (auto* edit : panel.findChildren<QLineEdit*>()) {
        if (edit->text() == QStringLiteral("old.png")) resourceEdit = edit;
    }
    assert(resourceEdit);
    resourceEdit->setText(replacement);
    assert(QMetaObject::invokeMethod(resourceEdit, "editingFinished", Qt::DirectConnection));
    QApplication::processEvents();
    const auto* node = doc.selectedNode();
    assert(node && node->size.x == 80 && node->size.y == 30);
    assert(node->scale.x == 2 && node->scale.y == 2);
    auto* width = panel.findChild<QDoubleSpinBox*>(QStringLiteral("spin_size_w"));
    auto* height = panel.findChild<QDoubleSpinBox*>(QStringLiteral("spin_size_h"));
    assert(width && height && width->value() == 80 && height->value() == 30);

    // Focus-out without a resource change must preserve a manually edited size.
    assert(doc.session().setNodeSize({0}, 160, 60));
    panel.refreshInspector(true);
    for (auto* edit : panel.findChildren<QLineEdit*>()) {
        if (edit->text() == replacement) {
            assert(QMetaObject::invokeMethod(edit, "editingFinished", Qt::DirectConnection));
            break;
        }
    }
    assert(doc.selectedNode()->size.x == 160 && doc.selectedNode()->size.y == 60);
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QTemporaryDir workspace;
    QTemporaryDir outside;
    assert(workspace.isValid() && outside.isValid());
    core::WorkspacePaths paths(pathFromQString(workspace.path()));
    paths.setCsdRoot(pathFromQString(workspace.path()));
    QImage image(80, 30, QImage::Format_ARGB32);
    image.fill(Qt::red);
    assert(image.save(workspace.filePath("new.png")));
    assert(image.save(outside.filePath("external.png")));
    replaceImage(paths, QStringLiteral("new.png"), 100, 100);
    replaceImage(paths, QStringLiteral("new.png"), 0, 0);
    replaceImage(paths, outside.filePath("external.png"), 100, 100);
    return 0;
}
