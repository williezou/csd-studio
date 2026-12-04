#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QImage>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSlider>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QToolButton>
#include <cassert>
#include <cmath>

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

static void testImageViewResetAndScaleAndOpacity(const core::WorkspacePaths& paths) {
    app::EditorDocument doc;
    assert(doc.session().loadFromString(R"(<GameProjectFile>
  <Content ctype="GameProjectContent"><Content>
    <ObjectData Name="Root" ctype="GameNodeObjectData">
      <Children><AbstractNodeData Name="Img" ActionTag="2" ctype="ImageViewObjectData" Alpha="255">
        <Size X="200" Y="90" />
        <Scale ScaleX="2" ScaleY="1" />
        <FileData Type="Normal" Path="new.png" Plist="" />
      </AbstractNodeData></Children>
    </ObjectData>
  </Content></Content>
</GameProjectFile>)"));
    doc.setSelection({0});
    renderer::AssetCache cache(paths);
    app::InspectorPanel panel(paths, &cache);
    panel.setDocument(&doc);

    // 1. ImageView Reset Size restores the texture's natural 80x30 dimensions.
    auto* btnReset = panel.findChild<QPushButton*>(QStringLiteral("btn_reset_size"));
    assert(btnReset && btnReset->isEnabled());
    btnReset->click();
    QApplication::processEvents();
    const auto* node = doc.selectedNode();
    assert(node && node->size.x == 80 && node->size.y == 30);

    // 2. Scale link proportionally updates the opposite axis.
    auto* btnLink = panel.findChild<QToolButton*>(QStringLiteral("btn_scale_link"));
    auto* spSx = panel.findChild<QDoubleSpinBox*>(QStringLiteral("spin_scale_x"));
    auto* spSy = panel.findChild<QDoubleSpinBox*>(QStringLiteral("spin_scale_y"));
    assert(btnLink && spSx && spSy);
    btnLink->setChecked(true);
    spSx->setValue(4.0);
    assert(std::abs(spSy->value() - 2.0) < 1e-4);
    assert(std::abs(doc.selectedNode()->scale.x - 4.0f) < 1e-4f);
    assert(std::abs(doc.selectedNode()->scale.y - 2.0f) < 1e-4f);
    spSy->setValue(1.0);
    assert(std::abs(spSx->value() - 2.0) < 1e-4);
    assert(std::abs(doc.selectedNode()->scale.x - 2.0f) < 1e-4f);
    assert(std::abs(doc.selectedNode()->scale.y - 1.0f) < 1e-4f);

    // 3. Opacity slider and spinbox stay in sync and update Alpha.
    auto* slider = panel.findChild<QSlider*>(QStringLiteral("slider_opacity"));
    auto* spin = panel.findChild<QSpinBox*>(QStringLiteral("spin_opacity"));
    assert(slider && spin && slider->value() == 255 && spin->value() == 255);
    slider->setValue(128);
    assert(spin->value() == 128);
    assert(doc.selectedNode()->alpha == 128);
    spin->setValue(64);
    assert(slider->value() == 64);
    assert(doc.selectedNode()->alpha == 64);
}

static void testExtendedWidgetInspectors(const core::WorkspacePaths& paths) {
    app::EditorDocument doc;
    assert(doc.session().loadFromString(R"(<GameProjectFile>
  <Content ctype="GameProjectContent"><Content>
    <ObjectData Name="Root" ctype="GameNodeObjectData">
      <Children>
        <AbstractNodeData Name="Bar" ActionTag="10" ctype="LoadingBarObjectData" ProgressInfo="40" ProgressType="Left_To_Right">
          <Size X="200" Y="20" />
          <ImageFileData Type="Normal" Path="new.png" Plist="" />
        </AbstractNodeData>
        <AbstractNodeData Name="Sld" ActionTag="11" ctype="SliderObjectData" PercentInfo="30" DisplayState="True">
          <Size X="200" Y="20" />
          <BackGroundData Type="Normal" Path="new.png" Plist="" />
        </AbstractNodeData>
        <AbstractNodeData Name="Input" ActionTag="12" ctype="TextFieldObjectData" PasswordEnable="False" MaxLengthEnable="False" MaxLengthText="10">
          <Size X="120" Y="24" />
        </AbstractNodeData>
        <AbstractNodeData Name="Box" ActionTag="13" ctype="PanelObjectData" ComboBoxIndex="1" BackColorAlpha="102">
          <Size X="200" Y="200" />
        </AbstractNodeData>
      </Children>
    </ObjectData>
  </Content></Content>
</GameProjectFile>)"));

    renderer::AssetCache cache(paths);
    app::InspectorPanel panel(paths, &cache);
    panel.setDocument(&doc);

    // LoadingBar: progress slider, direction combo, reset size.
    doc.setSelection({0});
    panel.refreshInspector(true);
    auto* lbSlider = panel.findChild<QSlider*>(QStringLiteral("slider_progress"));
    auto* lbSpin = panel.findChild<QSpinBox*>(QStringLiteral("spin_progress"));
    auto* lbDir = panel.findChild<QComboBox*>(QStringLiteral("combo_progress_type"));
    auto* lbReset = panel.findChild<QPushButton*>(QStringLiteral("btn_reset_size"));
    assert(lbSlider && lbSpin && lbDir && lbReset);
    lbSlider->setValue(75);
    assert(lbSpin->value() == 75 && doc.selectedNode()->progressInfo == 75);
    lbDir->setCurrentIndex(1);
    assert(doc.selectedNode()->loadingBarDirection == "Right_To_Left");
    lbReset->click();
    QApplication::processEvents();
    assert(doc.selectedNode()->size.x == 80 && doc.selectedNode()->size.y == 30);

    // Slider: percent slider & display state radio.
    doc.setSelection({1});
    panel.refreshInspector(true);
    auto* slSlider = panel.findChild<QSlider*>(QStringLiteral("slider_percent"));
    auto* slSpin = panel.findChild<QSpinBox*>(QStringLiteral("spin_percent"));
    auto* rbDisabled = panel.findChild<QRadioButton*>(QStringLiteral("radio_display_disabled"));
    assert(slSlider && slSpin && rbDisabled);
    slSlider->setValue(85);
    assert(slSpin->value() == 85 && doc.selectedNode()->percentInfo == 85);
    rbDisabled->setChecked(true);
    assert(!doc.selectedNode()->displayState);

    // TextField: password & max length toggles.
    doc.setSelection({2});
    panel.refreshInspector(true);
    auto* chkPwd = panel.findChild<QCheckBox*>(QStringLiteral("chk_tf_password"));
    auto* chkLen = panel.findChild<QCheckBox*>(QStringLiteral("chk_tf_max_length"));
    auto* spLen = panel.findChild<QSpinBox*>(QStringLiteral("spin_tf_max_length"));
    assert(chkPwd && chkLen && spLen);
    chkPwd->setChecked(true);
    chkLen->setChecked(true);
    spLen->setValue(24);
    assert(doc.selectedNode()->passwordEnable);
    assert(doc.selectedNode()->maxLengthEnable);
    assert(doc.selectedNode()->maxLengthText == 24);

    // Panel: background opacity slider sync.
    doc.setSelection({3});
    panel.refreshInspector(true);
    auto* bgSlider = panel.findChild<QSlider*>(QStringLiteral("slider_bg_opacity"));
    auto* bgSpin = panel.findChild<QSpinBox*>(QStringLiteral("spin_bg_opacity"));
    assert(bgSlider && bgSpin && bgSlider->value() == 102 && bgSpin->value() == 102);
    bgSlider->setValue(180);
    assert(bgSpin->value() == 180 && doc.selectedNode()->backColorAlpha == 180);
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
    testImageViewResetAndScaleAndOpacity(paths);
    testExtendedWidgetInspectors(paths);
    return 0;
}
