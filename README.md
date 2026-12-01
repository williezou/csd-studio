# CSD Studio

面向 Cocos Studio v3.10 工程的 macOS 原生 **C++17 + Qt 6** 工作台与 `CSD → CSB → Bundle` 工具链。

## 核心架构与特性

1. **Cocos Studio v3.10 风格的可停靠工作台（Qt 6 Native）**
   - **默认「推荐布局」**：左上「控件」库与左下「资源」常驻可见，中下「对象结构」与「输出与静态检查」左右并排，右侧「属性」检查器。
   - **双预设 + 自由定制**：`视图 → 窗口布局` 可在「推荐布局（控件/资源常显）」与「经典 Cocos Studio 布局（对象结构 | 控件 Tab 化）」之间切换；所有面板均可拖拽、分屏、Tab 合并或浮动，退出时自动记忆布局与窗口尺寸，下次启动原样恢复。
   - **文件 → 新建**：直接生成 Cocos Studio 3.10 兼容的 `场景 (Scene)` / `图层 (Layer)` / `节点 (Node)` `.csd`，以及 `图集 (SpriteSheet)` `.csi` 工程骨架；新文件自动打开并可立即拖拽控件。
   - **图集编辑器 (`.csi`)**：双击资源树中的 `.csi` 或新建图集即可打开；左侧为子图列表、中间为实时打包预览、右侧为图集属性，支持从资源树（可 ⌘/Shift 多选后批量拖入）或 Finder 拖入、添加/删除/上移/下移子图，窗口可「置顶」悬浮在其它窗口上方，并在打包预览中直接点击散图选中（⌘ 点选多选、Shift 连选，与左侧列表双向同步）；可编辑导出格式、MaxRects 排序、纹理间隔、正方形图集尺寸（128..4096，2 的幂次）、允许旋转、允许任意尺寸与裁剪透明边 (Alpha)；并可一键生成 Cocos/TexturePacker 兼容的 `.plist` + PNG/JPG 到工程 `res` 对应目录。
   - **「对象结构」**：纯净场景节点树（剥离 XML 属性子标签），支持类型徽标、显隐眼睛、防误触锁定、关键字实时过滤、多选（⌘/Shift 点选），以及 17 种标准控件 + 自定义控件分类库。
   - **资源树右键菜单**：新建文件、新建文件夹、导入资源、刷新、重命名、删除、打开所在文件夹；会保护正在编辑器中打开的文件不被误删/误改名，并在重命名/删除前扫描全工程 `.csd`/`.csi` 引用，发现仍被引用的资源时阻止操作。
   - **「资源」**：实时挂载工作区 `cocosstudio` 工程目录树，目录优先、同类按名称排序；图片行统一使用通用图片图标，鼠标悬停时在指针旁显示放大缩略图（含尺寸与图集说明），被 `.csi` 图集引用的源图左上角带紫色「A」角标，`.csd` / `.csi` 以 S / L / N / A 字母缩略图标识类型；新建、导入、重命名或删除资源后自动刷新，并保持当前展开目录与选中项；手动「刷新」会同步重载打开的 `.csd` / `.csi` 与纹理缓存（有未保存修改的文档保持原样）；支持 ⌘/Shift 多选后一次拖出多个资源。双击任意 `.csd` 在中央多文档标签栏打开，双击 `.csi` 打开图集编辑器。
   - **图集子图选择器**：属性检查器的图片字段（Sprite / ImageView、Button 三态、LoadingBar、容器背景）提供「图集」按钮；按 plist 过滤子图、查看缩略图与旋转/偏移还原预览，确定后自动写入 `Type="MarkedSubImage"`、`Path`（图集内帧名）与 `Plist`。
   - **中央「多标签原生场景视口」**：基于原生 `QWidget` + `QPainter` 的按需重绘（静止 0% CPU/GPU，拖拽满帧跟手），内置标尺、网格、原点十字、设计分辨率参考框、8 控制点缩放框、锚点准星与智能吸附线；直接解析 PNG / TexturePacker `.plist` 子图（含旋转裁剪还原）、九宫格、TTF 描边阴影、`.fnt` 位图字、`TextAtlas` 字符图集与嵌套 `ProjectNode`。支持框选多选、整组拖拽，以及 `编辑 → 对齐与分布` 的左/中/右、顶/中/底对齐与水平/垂直等距分布。
   - **右侧「属性」检查器**：单击节点后按控件 `ctype` 动态展示结构化分组表单（常规、位置与尺寸（含旋转/翻转/倾斜）、边距、颜色与透明度、九宫格、控件专属特性），修改实时同步画布；九宫格提供像素级编辑窗口（缩放、像素网格、拖动四边参考线、实时拉伸预览）；`RotationSkewX` 与 `RotationSkewY` 可在「倾斜 (Skew)」行独立编辑，两者不一致时行标题显示 ⚠，便于手动对齐。文件引用字段（图片 / 字体 / FNT / 子 CSD / TextAtlas 图集）支持从左侧资源树直接拖入，也支持从 Finder 拖入本地文件；TextAtlas 可编辑字符图、`CharWidth` / `CharHeight` / `StartChar`，自定义控件可编辑 `CustomClassName`；ScrollView / ListView 可编辑滚动方向、回弹、滚动条（显示/自动隐藏/延时）与列表项间距、排列方式。
   - **控件拖拽上画布**：「控件」库为 17 类控件程序化绘制矢量小图标（按钮胶囊、进度条、列表行、翻页点等）配合名称展示；拖任意控件到画布，拖拽中显示放大的控件缩略图（不附带名称文字），实时显示虚线落点预览，松手即在落点处新建节点——落点所在的容器（Panel / ScrollView / Button / 空节点等）自动成为父节点，坐标与 LayoutComponent 边距按落点换算；落在普通控件上则成为其兄弟节点。拖拽失败可 ⌘Z 撤销。
   - **节点结构编辑**：控件箱双击创建 17 类控件、对象结构右键新建子节点 / 重命名 (F2) / 复制 (⌘D) / 删除 (Delete)，层级树拖拽重排与跨父移动；新建节点自动按 Cocos Studio 规则生成 `<AbstractNodeData>`（含 LayoutComponent 边距、Tag/ActionTag 唯一化），全部结构变更均可 ⌘Z 逐字节撤销。
   - **复制 / 粘贴**：⌘C / ⌘V 支持单节点或框选多节点，跨文档粘贴时自动重命名重名节点、重新分配 `Tag` / `ActionTag`，并按目标父节点缩进重排；一次粘贴作为单个撤销步骤。
   - **工程设置与发布**：`文件 → 工程设置…` 读取/写回 Cocos Studio `.cfg` 的 `SolutionSize` 与 `PublishDirectory`（同时记忆每工程覆盖值）；`文件 → 发布工程…`（⌘⇧P）依次保存全部文档、重建图集、导出 CSB、复制图片/字体/图集/位图字体页等引用资源，并可运行资源引用与静态检查后汇总结果。
   - **中下「输出与静态检查」**：内置 `CsdLinter` 实时防呆检查，点击告警一键定位问题节点。
2. **字节级原位 XML 引擎 (`csdstudio_core`)**
   - 修改属性与拖拽节点采用最小字节区间替换（In-place Byte Patch），未改动的属性顺序、缩进、换行与 XML 实体（如 `&#xA;`）100% 逐字节保留；支持连续拖拽合并的 Undo/Redo 栈。
   - 已通过真实工程全量 `.csd` 语料的解析与无损往返回归验证（设置 `COCOS_STUDIO_ROOT` 即可对任意工作区复跑）。
3. **进程内原生 CSB 导出 (`csd2csb_lib` & `csd2csb` CLI)**
   - 编辑器直接静态链接 `csd2csb_lib`，`⌘E` 毫秒级编译输出与引擎 100% 一致的 FlatBuffers `.csb`；同时保留独立命令行工具供 AI Skill (`cocos-ui-rebuild`) 与脚本调用。
   - **导出目录可配置**：`文件 → 设置 CSB 导出目录…` 可把导出根目录指向任意目录（保持 CSD 相对路径结构，QSettings 记忆），`恢复默认导出目录（工程 res）` 一键回到工作区 `res` 目录。
   - **导出资源规则**：导出 CSD 时按图集引用同步输出 `.plist` 与纹理，图集源散图不重复导出，真正的散图照常导出；引用的图集尚未导出时自动生成到 `res` 对应目录。
   - **全工程批量导出 / 静态检查**：`文件 → 导出全部 CSB…` 一次编译工程内全部 `.csd` 并汇总失败与告警；`工具 → 全工程静态检查` 只读扫描全部 CSD，不产生任何文件。
   - **资源引用检查**：`工具 → 资源引用检查`（⌘⇧R）扫描全部 `.csd`/`.csi`，报告缺失文件、缺失子 CSD、缺失图集 plist、缺失子图与缺失图集纹理，结果写入「输出与静态检查」；也可在终端执行 `./build/CSDStudio --audit-resources`（配合 `COCOS_STUDIO_ROOT` / `COCOS_RES_ROOT`，有缺失时退出码为 1；未挂载工程时退出码为 2）。
   - **批量生成全部图集**：`工具 → 批量生成全部图集` 扫描工程内全部 `.csi`，按各自设置重新打包并覆盖输出到 `res` 对应目录，带进度与取消，最终汇总成功/失败数量。
   - **帮助菜单**：`帮助 → 关于 CSD Studio` 展示版本号、作者、Qt 版本与构建时间，另含「关于 Qt」。

## 构建与运行（macOS arm64 / x86_64）

依赖：`cmake`、`ninja`、Homebrew `qt`（Qt 6）。CSD 序列化所需的 cocos2d-x 头文件与 tinyxml2/flatbuffers 已内置在 `third_party/cocos2d-x/`，无需额外下载引擎源码。启动后可在设置中选择任意 Cocos Studio 工程目录，或通过 `COCOS_STUDIO_ROOT` / `COCOS_RES_ROOT` 指定。

```bash
# 1. 配置并编译全部目标（CSD Studio 桌面端 + csd2csb CLI + 单元测试）
cmake -S . -B build -G Ninja
cmake --build build

# 2. 运行单元测试（核心层 + 图集打包/导出/图集引用 + 资源审计 + 批量图集）
ctest --test-dir build --output-on-failure

# 2.1 终端资源引用检查（可选）
COCOS_STUDIO_ROOT=<cocosstudio> COCOS_RES_ROOT=<res> ./build/CSDStudio --audit-resources

# 3. 启动 CSD Studio 原生桌面工作台（可选传入初始打开的 .csd / .csi）
./build/CSDStudio
```

## 持续集成与发布

- `.github/workflows/ci.yml`：`main` 推送与 Pull Request 自动执行 Release 构建、`ctest` 与 DMG 打包，并保留 7 天构建产物。
- `.github/workflows/release.yml`：推送 `v*` 标签时自动构建 DMG、生成 `SHA256SUMS.txt` 并上传到对应 GitHub Release。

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
  - **test_csdstudio_core（调试单元测试）**：调试单元测试与全量 CSD 扫描
- 启动前会自动执行任务 **Build: Debug (build-debug)**（`cmake -S . -B build-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug` + `cmake --build`），Debug 产物在 `build-debug/`，不影响 Release 的 `build/`。
- 断点：在源码行号左侧点红点或 `F9`，`F5` 启动后命中断点；调试控制台支持 `p 变量`、`bt`、`watch`。
- 若用 CMake Tools 的调试按钮，需在状态栏先选择 Debug preset/kit；直接用上面的 launch 配置最省事。

## csd2csb 命令行独立用法

```bash
# 编译单个文件（输出即通过 FlatBuffers 校验）
./build/csd2csb/csd2csb input.csd out.csb

# 静态防呆检查（不产生产物）
./build/csd2csb/csd2csb --check input.csd

# 全工程批量编译（保持相对路径；可选 --check 同时输出静态告警）
./build/csd2csb/csd2csb --batch <cocosstudio目录> <res目录> --check
# 退出码：0 成功；1 有文件编译失败；3 编译成功但 --check 发现告警

# 全量回归：编译工作区全部 csd 并与参考 res 中同路径 csb 深层 diff
COCOS_ENGINE_ROOT=<engine> COCOS_STUDIO_ROOT=<cocosstudio> COCOS_RES_ROOT=<res> \
    node csd2csb/tests/batch_verify.cjs [refRoot]
```

## 目录结构

- `CMakeLists.txt`：根 CMake 工程（统一构建 `csd2csb_lib`、`csd2csb`、`csdstudio_core`、`CSDStudio` 与全部单元测试）
- `csd2csb/`：原生 `CSD → CSB` C++ 序列化库与 CLI（阶段 1）
- `src/core/`：`csdstudio_core` 纯 C++17 核心库（原位 XML 引擎、纯净 `SceneNode` 聚合模型、`UndoStack`、工作区路径解析）
- `src/renderer/`：图集 `.plist` 解析（`PlistAtlas`，供 `AssetCache` 与图集子图选择器共用）/ 散图 / 字体 / BMFont / 子 CSD 缓存与渲染支撑
- `src/app/`：Qt 6 五区停靠主窗口、多标签文档会话、`SceneViewport` 交互画布、图集编辑器/子图选择器/批量生成（`atlas/`）、资源引用审计（`ResourceAudit`）与各停靠面板
- `tests/`：C++ 核心层单元测试与真实工程扫描测试
- `third_party/cocos2d-x/`：内置的 cocos2d-x 头文件子集与 tinyxml2 / flatbuffers（含各自许可证）
- `docs/`：[调研与架构方案](docs/research-and-plan.md)、[csd2csb 阶段 1 验证报告](docs/csd2csb-verification.md)

## 许可证

本项目以 [MIT License](LICENSE) 开源。

- 运行时依赖 Qt 6（LGPLv3），以动态链接方式使用；分发二进制时请随附 Qt 的 LGPLv3 许可证与版权声明。
- `third_party/cocos2d-x/` 中的内置组件分别遵循 MIT（cocos2d-x 头文件）、Apache-2.0（FlatBuffers）、zlib（tinyxml2），详见各目录内的许可证文件。
