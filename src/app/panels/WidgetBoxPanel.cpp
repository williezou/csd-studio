#include "app/panels/WidgetBoxPanel.h"

#include <QKeyEvent>
#include <QMimeData>
#include <QVBoxLayout>

#include "app/WidgetTypes.h"

namespace csdstudio::app {

namespace {

constexpr int kRoleCtype = Qt::UserRole + 1;

// Catalog tree that can start a drag carrying the Cocos Studio ctype, so widgets can
// be dragged straight onto the canvas.
class WidgetTree : public QTreeWidget {
public:
    explicit WidgetTree(QWidget* parent = nullptr) : QTreeWidget(parent) {}

protected:
    QStringList mimeTypes() const override {
        return {QString::fromLatin1(kWidgetCtypeMimeType), QStringLiteral("text/plain")};
    }

    QMimeData* mimeData(const QList<QTreeWidgetItem*>& items) const override {
        // Only single concrete widgets are draggable (never group headers).
        if (items.size() != 1) return nullptr;
        const QString ctype = items.front()->data(0, kRoleCtype).toString();
        if (ctype.isEmpty()) return nullptr;
        auto* mime = new QMimeData;
        mime->setData(kWidgetCtypeMimeType, ctype.toUtf8());
        mime->setText(items.front()->text(0));
        return mime;
    }
};

struct WidgetEntry {
    const char* ctype;
    const char* label;
    const char* description;
};

struct WidgetGroup {
    const char* title;
    std::vector<WidgetEntry> entries;
};

const std::vector<WidgetGroup>& widgetCatalog() {
    static const std::vector<WidgetGroup> kCatalog = {
        {"基础节点 (Nodes)",
         {
             {"SingleNodeObjectData", "[N] Node (空节点)",
              "SingleNodeObjectData — 空挂点与坐标分组容器"},
             {"SpriteObjectData", "[S] Sprite (精灵)",
              "SpriteObjectData — 标准精灵/图集子图"},
             {"ProjectNodeObjectData", "[↗] ProjectNode (嵌套CSD)",
              "ProjectNodeObjectData — 引用其它 .csd 子界面"},
             {"ParticleObjectData", "[*] Particle (粒子)",
              "ParticleObjectData — .plist 粒子特效"},
         }},
        {"常用 UI 控件 (Widgets)",
         {
             {"ImageViewObjectData", "[I] ImageView (图片/九宫格)",
              "ImageViewObjectData — 支持 Scale9 九宫格拉伸"},
             {"ButtonObjectData", "[B] Button (按钮)",
              "ButtonObjectData — 三态图片 + 文本描边阴影按钮"},
             {"TextObjectData", "[T] Text (文本标签)",
              "TextObjectData — TTF/系统字体文本，支持描边阴影"},
             {"TextBMFontObjectData", "[F] TextBMFont (位图字)",
              "TextBMFontObjectData — .fnt 位图字体"},
             {"TextFieldObjectData", "[E] TextField (输入框)",
              "TextFieldObjectData — 文本输入框"},
             {"LoadingBarObjectData", "[LB] LoadingBar (进度条)",
              "LoadingBarObjectData — 进度条控件"},
             {"CheckBoxObjectData", "[CB] CheckBox (复选框)",
              "CheckBoxObjectData — 复选框控件"},
             {"SliderObjectData", "[SL] Slider (滑动条)",
              "SliderObjectData — 滑动条控件"},
             {"TextAtlasObjectData", "[TA] TextAtlas (数字图集)",
              "TextAtlasObjectData — 等宽字符图集标签"},
         }},
        {"布局容器 (Containers)",
         {
             {"PanelObjectData", "[P] Panel (基础容器)",
              "PanelObjectData — 裁剪/单色/渐变色/九宫格背景容器"},
             {"ScrollViewObjectData", "[SV] ScrollView (滚动层)",
              "ScrollViewObjectData — 滚动视图容器"},
             {"ListViewObjectData", "[LV] ListView (列表容器)",
              "ListViewObjectData — 线性排列滚动列表"},
             {"PageViewObjectData", "[PV] PageView (翻页容器)",
              "PageViewObjectData — 翻页容器"},
         }},
    };
    return kCatalog;
}

} // namespace

WidgetBoxPanel::WidgetBoxPanel(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);

    tree_ = new WidgetTree(this);
    tree_->setHeaderHidden(true);
    tree_->setIndentation(14);
    tree_->setIconSize(QSize(16, 16));
    // Drag a catalog entry onto the canvas to create that node under the cursor.
    tree_->setSelectionMode(QAbstractItemView::SingleSelection);
    tree_->setDragEnabled(true);
    tree_->setDragDropMode(QAbstractItemView::DragOnly);
    tree_->setDefaultDropAction(Qt::CopyAction);

    for (const auto& group : widgetCatalog()) {
        auto* groupItem = new QTreeWidgetItem(tree_, {QString::fromUtf8(group.title)});
        QFont gf = groupItem->font(0);
        gf.setBold(true);
        groupItem->setFont(0, gf);
        groupItem->setFlags(groupItem->flags() & ~(Qt::ItemIsSelectable | Qt::ItemIsDragEnabled));

        for (const auto& entry : group.entries) {
            auto* item = new QTreeWidgetItem(groupItem, {QString::fromUtf8(entry.label)});
            item->setData(0, kRoleCtype, QString::fromUtf8(entry.ctype));
            item->setToolTip(0, QString::fromUtf8(entry.description) +
                                    QStringLiteral("\n拖拽到画布：在落点处新建节点"
                                                   "\n双击或回车：添加到选中节点"));
        }
        groupItem->setExpanded(true);
    }

    auto requestCurrent = [this](QTreeWidgetItem* item) {
        if (!item) return;
        const QString ctype = item->data(0, kRoleCtype).toString();
        if (ctype.isEmpty()) return;
        emit widgetRequested(ctype, item->text(0));
    };
    // QTreeView emits `activated` for both double-click and Return, and a mouse double-click
    // also emits `doubleClicked`; connecting both would create the node twice.
    connect(tree_, &QTreeWidget::itemActivated, this,
            [requestCurrent](QTreeWidgetItem* item, int /*column*/) { requestCurrent(item); });

    layout->addWidget(tree_, 1);
}

} // namespace csdstudio::app
