# CSD Studio

面向 `engine` / `studioWorkspace` 的 macOS 原生 **C++17 + Qt 6** Cocos Studio v3.10 工作台与 `CSD → CSB → Bundle` 工具链。

## 核心架构与特性

1. **Cocos Studio v3.10 风格的可停靠工作台（Qt 6 Native）**
   - **默认「推荐布局」**：左上「控件」库与左下「资源」常驻可见，中下「对象结构」与「输出与静态检查」左右并排，右侧「属性」检查器。
   - **双预设 + 自由定制**：`视图 → 窗口布局` 可在「推荐布局（控件/资源常显）」与「经典 Cocos Studio 布局（对象结构 | 控件 Tab 化）」之间切换；所有面板均可拖拽、分屏、Tab 合并或浮动，退出时自动记忆布局与窗口尺寸，下次启动原样恢复。
   - **「对象结构」**：纯净场景节点树（剥离 XML 属性子标签），支持类型徽标、显隐眼睛、防误触锁定、关键字实时过滤，以及 17 种标准控件分类库。
   - **「资源」**：实时挂载 `studioWorkspace/cocosstudio` 全量工程目录树与缩略图尺寸预览，双击任意 `.csd` 在中央多文档标签栏打开。
   - **中央「多标签原生场景视口」**：基于原生 `QWidget` + `QPainter` 的按需重绘（静止 0% CPU/GPU，拖拽满帧跟手），内置标尺、网格、原点十字、设计分辨率参考框、8 控制点缩放框、锚点准星与智能吸附线；直接解析 PNG / TexturePacker `.plist` 子图（含旋转裁剪还原）、九宫格、TTF 描边阴影、`.fnt` 位图字与嵌套 `ProjectNode`。
   - **右侧「属性」检查器**：单击节点后按控件 `ctype` 动态展示结构化分组表单（常规、位置与尺寸、旋转/倾斜、边距、颜色与透明度、九宫格、控件专属特性），修改实时同步画布；`RotationSkewX` 与 `RotationSkewY` 可在「倾斜 (Skew)」行独立编辑，两者不一致时行标题显示 ⚠（对应静态检查的 `RotationSkewMismatch`，native 下可能触发 `CCNode::getRotation()` 断言）。
   - **控件拖拽上画布**：「控件」库为 17 类控件程序化绘制矢量小图标（按钮胶囊、进度条、列表行、翻页点等）配合名称展示；拖任意控件到画布，实时显示虚线落点预览，松手即在落点处新建节点——落点所在的容器（Panel / ScrollView / Button / 空节点等）自动成为父节点，坐标与 LayoutComponent 边距按落点换算；落在普通控件上则成为其兄弟节点。拖拽失败可 ⌘Z 撤销。
   - **节点结构编辑**：控件箱双击创建 17 类控件、对象结构右键新建子节点 / 重命名 (F2) / 复制 (⌘D) / 删除 (Delete)，层级树拖拽重排与跨父移动；新建节点自动按 Cocos Studio 规则生成 `<AbstractNodeData>`（含 LayoutComponent 边距、Tag/ActionTag 唯一化），全部结构变更均可 ⌘Z 逐字节撤销。
   - **中下「输出与静态检查」**：内置 `CsdLinter` 实时防呆检查，点击告警一键定位问题节点。
2. **字节级原位 XML 引擎 (`csdstudio_core`)**
   - 修改属性与拖拽节点采用最小字节区间替换（In-place Byte Patch），未改动的属性顺序、缩进、换行与 XML 实体（如 `&#xA;`）100% 逐字节保留；支持连续拖拽合并的 Undo/Redo 栈。
   - 已通过 `studioWorkspace/cocosstudio` 全部 **N 个 `.csd`（N 个纯净场景节点）** 解析与无损往返回归验证。
3. **进程内原生 CSB 导出 (`csd2csb_lib` & `csd2csb` CLI)**
   - 编辑器直接静态链接 `csd2csb_lib`，`⌘E` 毫秒级编译输出与引擎 100% 一致的 FlatBuffers `.csb`；同时保留独立命令行工具供 AI Skill (`cocos-ui-rebuild`) 与脚本调用。

## 构建与运行（macOS arm64 / x86_64）

依赖：`cmake`、`ninja`、Homebrew `qt`（Qt 6），默认查找同级目录 `../engine` 与 `../studioWorkspace`。

```bash
# 1. 配置并编译全部目标（CSD Studio 桌面端 + csd2csb CLI + 单元测试）
cmake -S . -B build -G Ninja
cmake --build build

# 2. 运行核心层单元测试（含 N 个真实 CSD 扫描校验）
ctest --test-dir build --output-on-failure

# 3. 启动 CSD Studio 原生桌面工作台（可选传入初始打开的 .csd）
./build/CSDStudio
```

## VS Code 开发环境

本工程使用 **clangd**（`llvm-vs-code-extensions.vscode-clangd`）做 C++ IntelliSense，索引来源是 CMake 导出的 `build/compile_commands.json`：

- 项目根目录的 `.clangd` 已固定 `CompilationDatabase: build`，无需在设置里传 `--compile-commands-dir`（`clangd.arguments` 不会展开 `${workspaceFolder}` 变量）。
- 首次打开或修改 CMake 后，先执行一次 `cmake -S . -B build -G Ninja`（或运行任务 **CMake: Configure (Ninja)**），确保 `build/compile_commands.json` 存在且最新。
- 若仍有红色波浪线，命令面板执行 **clangd: Restart language server**。
- 已安装 `ms-vscode.cpptools` 时，本工程默认关闭其 IntelliSense 引擎（`C_Cpp.intelliSenseEngine: disabled`），避免与 clangd 双重报错。
- VS Code 任务：**Build: CSD Studio + csd2csb (all)**、**Test: ctest (csdstudio_core)**、**Run: CSD Studio**。

## VS Code 断点调试

调试使用 **CodeLLDB**（`vadimcn.vscode-lldb`，LLDB 原生 macOS 后端），与 clangd 互不冲突。首次使用先在扩展面板安装 CodeLLDB。

- 调试配置在 `.vscode/launch.json`，按 `F5` 后从下拉选择：
  - **CSD Studio（调试）**：启动桌面工作台（Debug 构建）
  - **CSD Studio（调试，打开当前 .csd）**：把当前编辑器中的 `.csd` 作为参数传入
  - **csd2csb（调试当前 .csd）**：调试 CSD→CSB 序列化，产物写到 `tmp/debug_out.csb`
  - **test_csdstudio_core（调试单元测试）**：调试 N 个 CSD 全量回归
- 启动前会自动执行任务 **Build: Debug (build-debug)**（`cmake -S . -B build-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug` + `cmake --build`），Debug 产物在 `build-debug/`，不影响 Release 的 `build/`。
- 断点：在源码行号左侧点红点或 `F9`，`F5` 启动后命中断点；调试控制台支持 `p 变量`、`bt`、`watch`。
- 若用 CMake Tools 的调试按钮，需在状态栏先选择 Debug preset/kit；直接用上面的 launch 配置最省事。

## csd2csb 命令行独立用法

```bash
# 编译单个文件（输出即通过 FlatBuffers 校验）
./build/csd2csb/csd2csb input.csd out.csb

# 静态防呆检查（不产生产物）
./build/csd2csb/csd2csb --check input.csd

# 全量回归：编译 ../studioWorkspace/cocosstudio 全部 csd 并与 ../studioWorkspace/res 同路径 csb 深层 diff
node csd2csb/tests/batch_verify.cjs [refRoot]
```

## 目录结构

- `CMakeLists.txt`：根 CMake 工程（统一构建 `csd2csb_lib`、`csd2csb`、`csdstudio_core`、`CSD Studio` 与 `test_csdstudio_core`）
- `csd2csb/`：原生 `CSD → CSB` C++ 序列化库与 CLI（阶段 1）
- `src/core/`：`csdstudio_core` 纯 C++17 核心库（原位 XML 引擎、纯净 `SceneNode` 聚合模型、`UndoStack`、工作区路径解析）
- `src/renderer/`：图集 `.plist` / 散图 / 字体 / BMFont / 子 CSD 缓存与渲染支撑
- `src/app/`：Qt 6 五区停靠主窗口、多标签文档会话、`SceneViewport` 交互画布与各停靠面板
- `tests/`：C++ 核心层单元测试与真实仓库回归测试
- `docs/`：[调研与架构方案](docs/research-and-plan.md)、[csd2csb 阶段 1 验证报告](docs/csd2csb-verification.md)
