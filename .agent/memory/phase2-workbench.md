---
name: phase2-workbench
description: csdstudio 阶段 2——已废弃 Electron 切换为纯原生 C++17 + Qt 6 桌面工作台（CSD Studio），1:1 复刻 Cocos Studio v3.10 五区布局，打通多文档 Tab、工程资源树、纯净节点树、右侧强类型属性面板、原生画布与原位保存/导出
metadata:
  type: project
---

# 阶段 2：C++17 + Qt 6 原生工作台（2026-11-30）

## 架构决策变更

- **废弃 Electron + H5 引擎内嵌路线**：移除旧 `packages/` 目录。根因是预览若经磁盘编译 CSB + 同步 XHR 重载会导致明显卡顿，且 Web 技术栈多标签开销大。
- **全面统合为 C++17 + Qt 6.12 (`arm64`) 原生桌面应用**：
  1. `csd2csb` 拆分为 `csd2csb_lib` 静态库 + `csd2csb` CLI，编辑器进程内直接调用 `CsdSerializer` 毫秒级导出 `.csb` 与 `CsdLinter::checkXmlString` 内存态静态检查。
  2. `csdstudio_core`（`src/core/`）：纯 C++17 零 UI 依赖静态库，包含字节级原位 XML 引擎 `XmlDocument`、实体编解码 `AttributeCodec`、支持连续拖拽合并的 `UndoStack`、以及剥离了 `<Position>/<Size>/<FileData>` 等属性子标签的纯净 `SceneNode` 聚合模型 `CsdEditorSession`（已通过真实工程全量 `.csd` 的解析与无损往返测试）。
  3. `CSD Studio`（`src/renderer/` + `src/app/`）：
     - 1:1 复刻原版 Cocos Studio v3.10 五区可停靠布局（左上「对象结构 | 控件」、左下「资源」工程目录树、中上多文档 `QTabBar`、中央 `SceneViewport` 视口、中下「输出与静态检查」、右侧「属性」分组检查器）。
     - `AssetCache` 直接解析散图、TexturePacker `.plist`（含 `rotated` 与 `offset/sourceSize` 还原）、TTF/OTF 字体、AngelCode `.fnt` 位图字与嵌套 `ProjectNode` 子 CSD。
     - `SceneViewport` 基于原生 `QWidget` (`Qt::WA_OpaquePaintEvent`，macOS 下走 CoreGraphics/Metal 后备存储，规避 macOS Legacy OpenGL FBO 黑屏)，按需重绘（静止 0% 负载），支持标尺、网格、原点十字、设计分辨率框、点击拾取、拖拽移动（自动同步 `Left/Right/Top/BottomMargin` 与 `PrePosition`）、8 控制点缩放、方向键微调与智能对齐参考线。
     - 「属性」检查器「位置与尺寸」组：`旋转` 单值写入 `RotationSkewX == RotationSkewY`；`翻转` 独立一行（FlipX/FlipY 复选）；`倾斜 (Skew)` 行提供 X/Y 独立编辑（`setNodeRotationSkew`，mergeKey `insp-skew`）；X/Y 不一致时行标题显示 ⚠ 并提示 native `CCNode::getRotation()` 断言风险（对应 `CsdLinter` 的 `RotationSkewMismatch`，存量数据中该类警告较多，仅告警不阻断导出）。
     - 「控件」库用 `WidgetBoxPanel.cpp::makeWidgetIcon` 为 17 类 ctype 程序化绘制 20x20 QIcon（按钮胶囊/进度条/列表行/翻页点等），替代纯文字前缀，保留中文名称与拖拽 payload。
     - 「文件」菜单可设置 CSB 导出根目录（QSettings `export/csbDir`，保持 CSD 相对路径；空值=工作区 `res`，`WorkspacePaths::toCsbPath(csd, rootOverride)` 处理树外文件落到导出根目录）；「帮助」菜单提供关于对话框（版本号由 CMake `CSDSTUDIO_APP_VERSION` 注入、作者 Willie Zou、Qt 版本、构建时间；对外发布版本不展示本地工程路径）与关于 Qt。
     - 注意：`AbstractNodeData` 的 `IconVisible` 在真实 CSD 中是编辑器节点辅助小图标开关（大量可见精灵为 `IconVisible="False"`），控件实际显隐只由 `VisibleForFrame` 决定。

## 构建与测试命令

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
./build/CSDStudio
```

## VS Code / clangd 环境要点

- 本机只装了 clangd 扩展（无 cpptools）。`clangd.arguments` 中的 `${workspaceFolder}` **不会被展开**，因此编译数据库路径必须写在项目根 `.clangd` 的 `CompileFlags.CompilationDatabase: build`，否则所有 Qt 头与 C++17 特性都会报错。
- `c_cpp_properties.json` 需 `cppStandard: c++17` 且包含 `${workspaceFolder}/src`；如装 cpptools 则用 `compileCommands` 指向 `build/compile_commands.json`，并与 clangd 二选一。
- 排查命令：`clangd --check=src/app/MainWindow.cpp`；结尾的 `tweak: ExtractFunction ==> FAIL` 是 Apple clangd 自检噪声，不是代码诊断。
- 调试：VS Code + CodeLLDB (`vadimcn.vscode-lldb`)，`.vscode/launch.json` 提供 CSD Studio / csd2csb / test_csdstudio_core 四个配置，preLaunchTask 自动构建 `build-debug/`（Debug，Ninja）。已验证 lldb 可命中 `test_csdstudio_core.cpp` 源码断点，Qt 程序可在 lldb 下正常启动。

## M3 节点结构编辑（2026-11-30）

- `XmlDocument` 新增 `childElementIndent` / `makeInsertChildElementPatch` / `makeRemoveElementPatch`：用同一个 `BytePatch{start,end,text}` 表达元素插入（start==end）与整行删除，逆补丁天然支持逐字节撤销。
- `CsdEditorSession` 新增 `addNode / removeNode / renameNode / duplicateNode / moveNode`：按 ctype 生成与 Cocos Studio 3.10 一致的 `<AbstractNodeData>` 默认结构（17 类，含 LayoutComponent 边距、唯一 Tag/ActionTag、容器 `<Children>`），移动节点时按目标父级重新缩进；`moveNode` 用「先删除再插入」两条补丁组成单步撤销。
- UI：控件箱双击/回车创建（自动选择最近容器父级）、对象结构右键菜单与 F2/Delete/⌘D、拖拽重排（自定义 `HierarchyTree::dropEvent`，OnItem=成为子节点、Above/Below=同级插入）、画布无资源节点占位虚线框。
- 全量回归仍覆盖真实工程全部 CSD、0 错误；结构编辑生成的 CSD 可直接被 `csd2csb` 序列化为 CSB。

## 已修复崩溃：检查器自毁（2026-11-30）

- 症状：点击「启用九宫格 (Scale9Enable)」等会触发检查器重建的复选框时 `EXC_BAD_ACCESS`。
- 根因：`QScrollArea::setWidget()` 同步析构旧表单，而重建是在 `QCheckBox::toggled` 信号栈内直接调用的 → sender 被销毁后继续执行。
- 规则：**任何由面板内控件信号触发的 `refreshInspector(true)` 必须走 `scheduleInspectorRebuild()`（`QTimer::singleShot(0, ...)` 延迟到下一事件循环）**；构造函数 / `setDocument` 才可同步调用。

## macOS 原生菜单「弹开收不回」(2026-11-30)

- 现象：点击菜单栏左上角 **CSD Studio**（macOS 应用菜单，由 AppKit 在进程内绘制，不是应用自绘 UI）后下拉菜单停在屏幕上，点哪里都收不回。
- 结论：该菜单属于当前进程；只要进程被挂起（CodeLLDB 命中断点 / 停在 `EXC_BAD_ACCESS`）或主线程被阻塞，菜单就冻结在屏幕上且无法收回。用 `sample <pid>` 看到主线程停在 `-[NSApplication run] → nextEventMatchingMask → RunCurrentEventLoopInMode`（菜单跟踪期间也是同一栈），不能据此判断「进程还活着」。
- 恢复手段：Esc 连按 → 点桌面 → `⌘Tab` 切走再切回（Qt 官方 issue QTBUG-38707 的 workaround）→ 调试时点 VS Code 的 Continue/Stop → 最后 `pkill -f CSDStudio`（未保存内容本来就没写盘，不会丢文件）。
- 代码侧加固：`HierarchyPanel` 右键菜单由阻塞式 `QMenu::exec()` 改为 `new QMenu(this)` + `WA_DeleteOnClose` + `popup()`。`exec()` 在 macOS 上会开嵌套事件循环并在 Qt popup 内接管交互，与原生菜单栏跟踪叠加（QTBUG-30522 / 38707 / 105474 这一族问题）时容易出现菜单卡死。
- 冒烟：`./build/CSDStudio <csd> --smoke-select RankText --smoke-context-menu` 会在 300ms 后弹出右键菜单（popup 是独立顶层窗口，需用 `screencapture` 截屏，`win.grab()` 截不到）。

## 窗口布局：推荐预设 + 布局记忆（2026-11-30）

- 需求：让「控件」库常显；「对象结构」挪到「输出与静态检查」旁边。原五区布局把「对象结构 | 控件」做成 Tab，二者只能显示一个。
- 现 `视图 → 窗口布局` 提供两套预设：
  - **推荐布局（控件/资源常显）** = 左栏「控件」+「资源」，底部「对象结构」与「输出与静态检查」左右并排，右侧「属性」；
  - **经典 Cocos Studio 布局** = 原 `对象结构 | 控件` Tab 化版本。
- 布局记忆：`closeEvent` 里 `QMainWindow::saveState/saveGeometry` 写入 `QSettings`（键 `ui/windowLayout` / `ui/windowGeometry`，`kDockLayoutVersion = 1`），启动时 `restoreState` 成功就沿用，否则套用推荐布局。
- 踩坑与规则：
  1. macOS 上 `QSettings` 的域名是 **`com.csdstudio.CSDStudio`（全小写 csdstudio）**，测试前清理要用 `defaults delete com.csdstudio.CSDStudio`，否则会误以为预设没生效（其实是恢复了上次保存的布局）。
  2. 构造期间（`show()` 之前）调用的 `resizeDocks()` 只是建议值，需再 `QTimer::singleShot(0, ...)` 补一次；**且底部横向 resize 要放在最后**，前面的横向重排会重置底部分栏比例。
  3. 底部 dock 区横跨中央列，若给它过宽的横向目标会把「属性」挤窄；`inspectorDock_->setMinimumWidth(340)` 兜底，避免属性表单被裁切。
  4. `QMainWindow::saveState()` 要求工具栏有 `objectName`，否则运行时打印 `'objectName' not set for QToolBar` 警告（已设 `ToolBar_Main`）。
- 冒烟：`--smoke-layout classic|recommended` 可脚本化验证两套预设；`--smoke-context-menu` 验证节点右键菜单（popup 需 `screencapture` 截屏）。

## 控件拖拽到画布新建节点（2026-11-30）

- 交互：从「控件」库树拖任意控件到画布 → 画布显示蓝色虚线落点预览（按该 ctype 默认尺寸，0 尺寸节点显示十字靶环）→ 松手在落点新建节点并被选中，一次 ⌘Z 撤销。
- 实现链路：
  1. `src/app/WidgetTypes.h`：统一 `kWidgetCtypeMimeType = "application/x-csdstudio-widget"` 与 `ctypeAcceptsChildren()`（原本是 MainWindow.cpp 内部函数，现已共享给 SceneViewport）。
  2. `WidgetBoxPanel.cpp`：内部 `WidgetTree : QTreeWidget` 重写 `mimeTypes()/mimeData()`，拖动负载只放 ctype；树设 `DragOnly + CopyAction`，分组标题项去掉 `ItemIsDragEnabled`。
  3. `SceneViewport`：`setAcceptDrops(true)` + `dragEnter/dragMove/dragLeave/dropEvent`；`dropParentPathFor()` 用 `pickTopmostNode()` 找落点节点（容器→自身，叶子→父级，空白→根），`parentLocalPoint()` 用该父节点 `RenderedItem.localToWorld` 的逆变换把屏幕点换算成父级局部坐标（根节点即世界坐标）。
  4. `MainWindow::createNodeFromWidgetDrop()`：`AddNodeOptions{hasPosition=true}` 调 `CsdEditorSession::addNode()`，失败回退 `activeInsertionParent()`；`refreshAfterStructuralChange()` 选中新节点。
  5. 核心新增 `CsdEditorSession::defaultSizeForCtype()`（供预览与测试复用）。
- 注意：`QTreeWidget::mimeData/mimeTypes` 必须是 `override`（由内部 `QTreeModel` 回调），返回 `nullptr` 时 Qt 不会启动拖拽，正好用来屏蔽分组标题。
- 冒烟：`--smoke-drop <ctype> <x> <y>`（视口局部坐标，真实走落点创建）与 `--smoke-drop-preview <ctype> <x> <y>`（只画虚线预览，不落盘）。
- 测试：`tests/test_csdstudio_core.cpp::testDropStyleNodeCreation()` 覆盖默认尺寸表、指定坐标创建、容器内边距换算（左/右/上/下 Margin）与撤销/重做。
