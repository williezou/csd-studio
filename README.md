# CSD Studio

面向 Cocos Studio v3.10 工程的 macOS 原生编辑器（**C++17 + Qt 6**），可直接打开、编辑、保存 `.csd` / `.csi`，并在进程内导出 `.csb` / JSON。

当前版本：**1.6.11**

- **无损编辑**：修改只替换改动的字节，未改动的属性顺序、缩进、换行与 XML 实体逐字节保留，所有编辑可撤销。
- **原生性能**：画布基于 `QWidget` + `QPainter` 按需重绘，静止时不占 CPU/GPU。
- **与引擎一致的导出**：内置 `csd2csb`，输出与 Cocos 引擎一致的 FlatBuffers `.csb`。

## 功能

### 工作台

- 可停靠面板：控件、资源、对象结构、属性、时间轴、输出与静态检查。面板可拖拽、分屏、Tab 合并或浮动，退出时记忆布局与窗口尺寸。
- 退出时记住上次挂载的 `cocosstudio` 目录与打开的 CSD 标签，下次启动自动恢复。
- `视图 → 窗口布局` 提供两套预设：「推荐布局」（控件 / 资源常显）与「经典 Cocos Studio 布局」。
- `文件 → 新建` 生成 Cocos Studio 3.10 兼容的场景 / 图层 / 节点 `.csd` 与图集 `.csi`。
- 中央多文档标签栏，可同时编辑多个 `.csd`；标签右键可关闭当前 / 所有 / 其他标签、保存当前 / 全部保存、打开所在文件夹。

### 画布

- 标尺、网格、原点十字、设计分辨率参考框，可从标尺拖出参考线（`视图 → 清除参考线`）。
- 8 控制点缩放框、旋转手柄、锚点准星与智能吸附线。
- 框选多选、整组拖拽，`编辑 → 对齐与分布` 支持六向对齐与等距分布。
- 渲染 PNG、TexturePacker `.plist` 子图（含旋转裁剪还原）、九宫格、TTF 描边阴影、`.fnt` 位图字、`TextAtlas`、嵌套 `ProjectNode`，粒子节点实时播放发散动画。
- **Spine 预览**：Spine 节点在画布独立播放骨骼动画（循环 / 单播，可与时间轴预览并存），支持 3.x JSON + `.atlas`、区域 / Mesh / 加权 Mesh、皮肤与插槽颜色，并在属性面板列出当前动画的事件（名称、时间与 Int/Float/String/Volume 参数）。
- **适配预览**：按多种设备分辨率预览，按引擎 `main.js` 的固定高度策略与 LayoutComponent 的百分比 / 拉伸 / 贴边规则重排节点，标注设计框与设备可视框。
- 从「控件」库拖控件到画布即新建节点，落点所在容器自动成为父节点。

### 节点与属性

- **对象结构**：节点树、类型徽标、显隐、锁定、关键字过滤、⌘ / Shift 多选、拖拽重排与跨父移动。
- 右键新建子节点、重命名（F2）、复制（⌘D）、删除（Delete）；⌘C / ⌘V 支持多节点及跨文档粘贴，自动处理重名与 `Tag` / `ActionTag`。
- **属性检查器**：按控件类型分组展示常规、位置与尺寸（旋转 / 翻转 / 倾斜）、边距、颜色与透明度、九宫格及控件专属属性，修改实时同步画布。取色器支持直接输入 RGB / 十六进制色值。
- 九宫格像素级编辑窗口：缩放、像素网格、拖动四边、实时拉伸预览。
- 图片 / 字体 / 子 CSD / 图集字段可从资源树或 Finder 拖入；「图集」按钮打开子图选择器，写入 `MarkedSubImage`。图片字段在输入、浏览或拖入源图时，会自动识别该图是否被 `.csi` 图集打包，若已打包则直接写成 `MarkedSubImage`（子图名 + plist），不会被当成散图。
- 粒子节点可选择 `.plist` 数据来源并查看粒子信息。
- **Spine 节点**（控件面板拖入或右键新建）：属性面板选择 3.x 骨架 `.json`（同目录需有同名 `.atlas` 与贴图），可切换动画、皮肤、循环 / 单播并重播，只读列出当前皮肤的插槽、所属骨骼与附件，以及所选动画的事件关键帧（动画下拉会标注各动画的事件数量）；「事件写入时间轴」会把事件按 60 fps 写成节点的 `FrameEvent` 轨道（csd2csb 导出为 CSB `EventFrame`，供运行时按事件驱动 Spine）。预览信息以 `CustomClassName="Spine"` 与 `SpineAnimation` / `SpineSkin` / `SpineLoop` 属性写入 CSD；CSB 只导出 `CustomClassName`，运行时仍按节点名绑定骨骼。

### 动画时间轴

交互参考 Spine：

- **关键帧**：选中节点按 `K` 写入当前值；双击轨道空白处插入关键帧；拖动、删除、复制粘贴关键帧，多选拖动时覆盖冲突帧。
- **选择**：单击、⌘ 切换、Shift 追加、空白处拖动框选；`⌘A` 全选可见轨道。
- **运动曲线**：缓动预设与自定义贝塞尔，可批量应用到所选关键帧；可直接编辑关键帧数值。
- **属性轨道**：为选中节点单独添加或删除位置、缩放、旋转、透明度、颜色、可见轨道（工具栏「属性轨道 ▾」或节点行右键）。
- **动画片段**：新建、重命名、删除片段，修改动画时长与速度。
- **浏览**：⌘ + 滚轮缩放、Shift + 滚轮或中键平移、横向滚动条；帧标尺固定在顶部，可拖动定位。
- **分组**：轨道按节点分组并可折叠，折叠后节点行显示汇总关键帧；在画布或层级选中节点时自动高亮并滚动到其轨道。

| 快捷键 | 作用 |
| --- | --- |
| `K` | 写入关键帧 |
| `Space` | 播放 / 暂停 |
| `←` / `→` | 上一帧 / 下一帧 |
| `Shift + ←` / `Shift + →` | 上一个 / 下一个关键帧 |
| `Home` / `End` | 跳到片段开头 / 结尾 |
| `Delete` | 删除所选关键帧 |
| `⌘C` / `⌘V` | 复制 / 粘贴关键帧（粘贴到当前帧） |
| `Esc` | 取消选择 |

所有时间轴编辑都按字节级补丁写回，每次操作是一个撤销步骤。

### 资源与图集

- **资源树**：挂载工作区 `cocosstudio` 目录。搜索可命中任意子目录中的 `.csd` / 图片，清空搜索后回到工程根目录。图片显示缩略图，悬停放大预览；`.csd` 标注 Scene / Layer / Node 类型；被图集引用的源图带「A」角标。
- `.plist` 图集可在资源树中展开，显示散图缩略图，双击大图预览，拖入画布或对象结构可创建 Sprite。
- 工程目录内的图片文件（PNG / JPG）可直接从资源树或 Finder 拖到画布或对象结构，自动创建对应贴图的 Sprite 并按原图尺寸铺满；被 `.csi` 图集打包的图片会写成 `MarkedSubImage`，散图写成 `Normal`。
- 右键新建、导入、重命名、删除、打开所在文件夹；重命名 / 删除前扫描全工程引用，仍被引用的资源会阻止操作。
- 手动刷新会重载未修改的打开文档、图集编辑器与纹理缓存。
- **图集编辑器（`.csi`）**：子图列表、实时打包预览、图集属性；支持批量拖入、窗口置顶、在预览中点选子图；可设置导出格式、MaxRects 排序、间隔、尺寸、旋转与裁剪透明边，一键生成 `.plist` + PNG / JPG。

### 导出与发布

- `⌘E` 导出当前 CSB；`文件 → 设置 CSB 导出目录…` 可自定义导出根目录（保持相对路径结构）。
- 导出 CSD 时同步输出其引用的图集 `.plist` 与纹理，图集源散图不重复导出。
- 工程设置可选导出内容（CSB / JSON），JSON 的 `ctype`、属性顺序与换行均与 Cocos Studio 一致；未修改的 CSD 重新导出不会产生 git 差异。
- `文件 → 导出全部 CSB…` 批量编译全部 `.csd` 并汇总失败与告警。
- `文件 → 发布工程…`（⌘⇧P）：保存全部文档、重建图集、导出 CSB、复制引用资源，并汇总检查结果。
- `文件 → 工程设置…` 读写 `.cfg` 的 `SolutionSize` 与 `PublishDirectory`。

### 检查工具

- **静态检查**：内置 `CsdLinter`，点击告警定位问题节点；`工具 → 全工程静态检查` 只读扫描全部 CSD。
- **资源引用检查**：`工具 → 资源引用检查`（⌘⇧R）报告缺失的文件、子 CSD、图集 plist、子图与纹理。
- **批量生成全部图集**：`工具 → 批量生成全部图集` 按各 `.csi` 设置重新打包。

## 构建与运行

支持 macOS（arm64 / x86_64）与 Windows（x64，MSVC 2022）。

### macOS

依赖：`cmake`、`ninja`、Homebrew `qt`（Qt 6）。cocos2d-x 头文件与 tinyxml2 / flatbuffers 已内置在 `third_party/cocos2d-x/`。

```bash
# 配置并编译（CSDStudio + csd2csb CLI + 单元测试）
cmake -S . -B build -G Ninja
cmake --build build

# 运行单元测试
ctest --test-dir build --output-on-failure

# 启动编辑器（可选传入要打开的 .csd / .csi）
./build/CSDStudio
```

启动后可在设置中选择 Cocos Studio 工程目录，或用环境变量 `COCOS_STUDIO_ROOT` / `COCOS_RES_ROOT` 指定。

打包 DMG：

```bash
./scripts/package_macos.sh
# 输出 dist/CSDStudio-<version>-macOS-<arch>.dmg
```

### Windows

依赖：CMake、Ninja、Qt 6（MSVC 2022 x64）与 zlib。zlib 建议通过 vcpkg 安装为静态库（`static-md`，匹配 Qt 的动态运行时），打包时无需额外 DLL：

```powershell
vcpkg install zlib:x64-windows-static-md
```

在 “x64 Native Tools Command Prompt for VS 2022” 或已执行 `vcvars64.bat` 的终端中：

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_INSTALLATION_ROOT\scripts\buildsystems\vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static-md
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

如果找不到 Qt，追加 `-DCMAKE_PREFIX_PATH="C:\Qt\6.8.3\msvc2022_64"`。

打包可运行的 zip（windeployqt 复制 Qt DLL 与插件）：

```powershell
.\scripts\package_windows.ps1 -QtBin "C:\Qt\6.8.3\msvc2022_64\bin"
# 输出 dist/CSDStudio-<version>-Windows-x64.zip
```

> 测试目标显式关闭了 `NDEBUG`，Release 构建下断言同样生效，无需额外配置 Debug 构建。

### 命令行

```bash
# 资源引用检查：有缺失时退出码 1，未挂载工程时退出码 2
COCOS_STUDIO_ROOT=<cocosstudio> COCOS_RES_ROOT=<res> ./build/CSDStudio --audit-resources

# 编译单个文件
./build/csd2csb/csd2csb input.csd out.csb

# 静态检查（不产生产物）
./build/csd2csb/csd2csb --check input.csd

# 全工程批量编译（保持相对路径）
# 退出码：0 成功；1 有文件编译失败；3 编译成功但 --check 发现告警
./build/csd2csb/csd2csb --batch <cocosstudio目录> <res目录> --check

# 全量回归：编译全部 csd 并与参考 res 中同路径 csb 深层 diff
COCOS_ENGINE_ROOT=<engine> COCOS_STUDIO_ROOT=<cocosstudio> COCOS_RES_ROOT=<res> \
    node csd2csb/tests/batch_verify.cjs [refRoot]
```

`csd2csb` 也供 AI Skill（`cocos-ui-rebuild`）与脚本调用。

## 开发

### VS Code

- **IntelliSense**：使用 clangd（`llvm-vs-code-extensions.vscode-clangd`），根目录 `.clangd` 已指向 `build/compile_commands.json`。首次打开或修改 CMake 后先执行一次 `cmake -S . -B build -G Ninja`；仍有误报时执行 **clangd: Restart language server**。已安装 `ms-vscode.cpptools` 时其 IntelliSense 默认关闭，避免重复报错。
- **任务**：**Build: CSD Studio + csd2csb (all)**、**Test: ctest (csdstudio_core)**、**Run: CSD Studio**。
- **调试**：使用 CodeLLDB（`vadimcn.vscode-lldb`）。`F5` 前会自动执行 **Build: Debug (build-debug)**，Debug 产物在 `build-debug/`。`.vscode/launch.json` 提供：
  - **CSD Studio（调试）**
  - **CSD Studio（调试，打开当前 .csd）**
  - **csd2csb（调试当前 .csd）**：产物写到 `tmp/debug_out.csb`
  - **test_csdstudio_core（调试单元测试）**

### 持续集成与发布

- `.github/workflows/ci.yml`：推送 `main` 与 Pull Request 时执行 macOS（arm64 / x86_64）与 Windows x64 的 Release 构建、`ctest` 与打包，构建产物保留 7 天。
- `.github/workflows/release.yml`：推送 `v*` 标签时构建 DMG 与 Windows zip、生成 `SHA256SUMS.txt` 并上传到 GitHub Release。

## 目录结构

| 路径 | 内容 |
| --- | --- |
| `CMakeLists.txt` | 根工程，构建 `csd2csb_lib`、`csd2csb`、`csdstudio_core`、`CSDStudio` 与全部测试 |
| `csd2csb/` | `CSD → CSB` 序列化库与 CLI |
| `src/core/` | `csdstudio_core`：字节级 XML 引擎、`SceneNode` 模型、动画数据、`UndoStack`、工作区路径解析 |
| `src/renderer/` | `.plist` 图集解析与散图 / 字体 / BMFont / 子 CSD / 粒子 / Spine 缓存与绘制 |
| `src/app/` | 主窗口、多标签文档、画布（`viewport/`）、图集编辑器（`atlas/`）、各停靠面板（`panels/`，含时间轴）与对话框 |
| `tests/` | 核心层、图集、资源、时间轴等单元测试与真实工程扫描测试 |
| `third_party/cocos2d-x/` | cocos2d-x 头文件子集与 tinyxml2 / flatbuffers（含许可证） |
| `docs/` | [调研与架构方案](docs/research-and-plan.md)、[csd2csb 验证报告](docs/csd2csb-verification.md) |

核心库已在真实工程全量 `.csd` 语料上做过解析与无损往返回归验证，设置 `COCOS_STUDIO_ROOT` 即可对任意工作区复跑。

## 许可证

本项目以 [MIT License](LICENSE) 开源。

- 运行时动态链接 Qt 6（LGPLv3）；分发二进制时请随附 Qt 的 LGPLv3 许可证与版权声明。
- `third_party/cocos2d-x/` 中的组件分别遵循 MIT（cocos2d-x 头文件）、Apache-2.0（FlatBuffers）、zlib（tinyxml2），详见各目录内的许可证文件。
