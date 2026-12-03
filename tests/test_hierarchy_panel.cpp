#include <QAction>
#include <QApplication>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QTreeWidget>
#include <cassert>

#include "app/EditorDocument.h"
#include "app/panels/HierarchyPanel.h"

using namespace csdstudio;

namespace {

constexpr const char* kSceneXml = R"(<GameProjectFile>
  <Content ctype="GameProjectContent"><Content>
    <ObjectData Name="Root" ctype="GameNodeObjectData">
      <Children><AbstractNodeData Name="Sprite" ActionTag="1" ctype="SpriteObjectData">
        <Size X="100" Y="100" />
        <Children><AbstractNodeData Name="ChildNode" ActionTag="2" ctype="SingleNodeObjectData">
          <Size X="20" Y="20" />
          <Children><AbstractNodeData Name="GrandChild" ActionTag="3" ctype="SingleNodeObjectData">
            <Size X="10" Y="10" />
          </AbstractNodeData></Children>
        </AbstractNodeData></Children>
      </AbstractNodeData></Children>
    </ObjectData>
  </Content></Content>
</GameProjectFile>)";

void pumpEvents(int milliseconds) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < milliseconds) QApplication::processEvents();
}

// MainWindow refreshes the tree when a rename request fails; that is what used to
// destroy the item (and its editor) right after the inline edit started.
void connectMainWindowRenameHandler(app::HierarchyPanel& panel, app::EditorDocument& doc) {
    QObject::connect(&panel, &app::HierarchyPanel::renameNodeRequested, &panel,
                     [&panel, &doc](const std::vector<int>& path, const QString& newName) {
                         if (!doc.session().renameNode(path, newName.toStdString())) {
                             panel.refreshTree();
                         }
                     });
}

QTreeWidget* preparePanel(app::HierarchyPanel& panel, app::EditorDocument& doc) {
    assert(doc.session().loadFromString(kSceneXml));
    doc.setSelection({0});
    panel.setDocument(&doc);
    connectMainWindowRenameHandler(panel, doc);
    panel.resize(400, 300);
    panel.show();
    QApplication::processEvents();

    auto* tree = panel.findChild<QTreeWidget*>();
    assert(tree && tree->topLevelItemCount() == 1);
    QTreeWidgetItem* sprite = tree->topLevelItem(0)->child(0);
    assert(sprite);
    tree->setCurrentItem(sprite);
    return tree;
}

void assertEditorOpen(QTreeWidget* tree) {
    pumpEvents(200);
    QLineEdit* editor = tree->viewport()->findChild<QLineEdit*>();
    assert(editor && editor->isVisible());
    // A failed rename would have rebuilt the tree; the item must still be there.
    assert(tree->topLevelItemCount() == 1);
    assert(tree->topLevelItem(0)->child(0));
}

void testInlineRenameWithF2() {
    app::EditorDocument doc;
    app::HierarchyPanel panel;
    QTreeWidget* tree = preparePanel(panel, doc);

    QKeyEvent key(QEvent::KeyPress, Qt::Key_F2, Qt::NoModifier);
    QApplication::sendEvent(tree, &key);
    assertEditorOpen(tree);
}

QMenu* findVisibleMenu() {
    QMenu* menu = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets()) {
        if (auto* candidate = qobject_cast<QMenu*>(widget);
            candidate && candidate->isVisible()) {
            menu = candidate;
        }
    }
    return menu;
}

QAction* findMenuAction(QMenu* menu, const QString& textPart) {
    for (QAction* action : menu->actions()) {
        if (action->text().contains(textPart)) return action;
    }
    return nullptr;
}

void testInlineRenameFromContextMenu() {
    app::EditorDocument doc;
    app::HierarchyPanel panel;
    QTreeWidget* tree = preparePanel(panel, doc);

    panel.showContextMenuAtSelectionForSmoke();
    QApplication::processEvents();

    QMenu* menu = findVisibleMenu();
    assert(menu);
    QAction* renameAction = findMenuAction(menu, QStringLiteral("重命名"));
    assert(renameAction);

    renameAction->trigger();
    assertEditorOpen(tree);
}

void testRootRenameFromContextMenu() {
    app::EditorDocument doc;
    app::HierarchyPanel panel;
    QTreeWidget* tree = preparePanel(panel, doc);

    QTreeWidgetItem* root = tree->topLevelItem(0);
    assert(root);
    tree->setCurrentItem(root);

    panel.showContextMenuAtSelectionForSmoke();
    QApplication::processEvents();

    QMenu* menu = findVisibleMenu();
    assert(menu);
    // The root can be renamed but not copied/deleted.
    QAction* renameAction = findMenuAction(menu, QStringLiteral("重命名"));
    assert(renameAction);
    assert(!findMenuAction(menu, QStringLiteral("复制节点")));
    assert(!findMenuAction(menu, QStringLiteral("删除节点")));

    renameAction->trigger();
    assertEditorOpen(tree);

    QLineEdit* editor = tree->viewport()->findChild<QLineEdit*>();
    assert(editor);
    editor->setText(QStringLiteral("RenamedRoot"));
    QKeyEvent commit(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(editor, &commit);
    pumpEvents(150);

    assert(doc.session().nodeAt({})->name == "RenamedRoot");
    assert(tree->topLevelItem(0)->text(0) == QStringLiteral("RenamedRoot"));
}

void testCollapseParentCollapsesDescendants() {
    app::EditorDocument doc;
    app::HierarchyPanel panel;
    QTreeWidget* tree = preparePanel(panel, doc);

    QTreeWidgetItem* root = tree->topLevelItem(0);
    QTreeWidgetItem* sprite = root->child(0);
    QTreeWidgetItem* child = sprite->child(0);
    QTreeWidgetItem* grandChild = child->child(0);
    assert(child && grandChild);

    root->setExpanded(true);
    sprite->setExpanded(true);
    child->setExpanded(true);
    assert(sprite->isExpanded() && child->isExpanded());

    // Collapsing the root collapses every descendant, not just hides them.
    root->setExpanded(false);
    assert(!sprite->isExpanded());
    assert(!child->isExpanded());

    // Same rule for any non-root parent.
    root->setExpanded(true);
    sprite->setExpanded(true);
    child->setExpanded(true);
    assert(child->isExpanded());
    sprite->setExpanded(false);
    assert(!child->isExpanded());

    // The collapsed state survives a refreshTree() rebuild.
    root->setExpanded(false);
    panel.refreshTree();
    root = tree->topLevelItem(0);
    sprite = root->child(0);
    child = sprite->child(0);
    assert(!root->isExpanded());
    assert(!sprite->isExpanded());
    assert(!child->isExpanded());
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    testInlineRenameWithF2();
    testInlineRenameFromContextMenu();
    testRootRenameFromContextMenu();
    testCollapseParentCollapsesDescendants();
    return 0;
}
