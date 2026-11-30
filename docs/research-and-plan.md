# Mac AI 版 Cocos Studio (`csdstudio`) 调研与立项文档

> 创建日期：2026-11-27
> 关联仓库：
> - 运行时与引擎工程：`../engine`
> - Cocos Studio 源资源工程：`../studioWorkspace`
> - AI UI 重建 Skill：`skills/cocos-ui-rebuild/SKILL.md`（或 `skills/cocos-ui-rebuild/SKILL.md`）

---

## 一、 项目背景与核心定位

旧版 Windows Cocos Studio (v3.10.0.0) 笨重、依赖 Windows 环境、容易出错，且无法与现有的 AI 工作流直接打通。本项目旨在 macOS 上构建一套专为 `engine` / `studioWorkspace` 定制的现代化 UI 生产工作台。

### 核心设计思路
不再从零复刻一个大而全的传统图形编辑器，而是打造**“AI 生成初版 + 可视化精调 + 原生导出 CSB + 一键构建 Bundle”**的闭环流水线：

1. **从 0 到 80% 交给 AI 与脚本 (`cocos-ui-rebuild`)**
   - 输入设计稿与散图，自动执行素材盘点 (`inventory`)、生成图集描述 (`csi`)、本地合成图集 (`pack_atlas.py`)，并由大模型生成布局参数与初版 `.csd` 文件。
2. **从 80% 到 100% 交给可视化编辑器 (`csdstudio`)**
   - 直接加载并实时渲染 `.csd`，提供节点树、画布拖拽/缩放手柄、对齐吸附与高频属性面板（字号、颜色、描边、阴影、斜体、九宫格、百分比与边距约束等）。
   - 采用 **XML 原位修改 (In-place Patch)** 策略写回 `.csd`，严守“保存不丢属性、不破坏未编辑节点”红线。
3. **交付闭环一键化**
   - 保存即运行静态规范校验（拦截 `BarEnabled`、`InnerNodeSize` 浮点、`rotationSkewX != Y` 等历史缺陷）。
   - 调用原生 C++ CLI (`csd2csb`) 导出 `.csb` 至 `engine/res`。
   - 一键联动 `buildTools/tools/buildBundles.js` 完成 `remote` 增量打包、`asset-catalog.json` 更新与依赖检查。

---

## 二、 资产与引擎可行性调研（实测数据）

### 1. `studioWorkspace/cocosstudio` 全量 CSD 扫描结果
对仓库内全部 **N 个 `.csd` 文件（共 N 个 `<AbstractNodeData>` 节点）** 进行了全量扫描：

#### (1) 节点类型分布（共 17 种标准控件，无自定义派生类）
| 排名 | `ctype` | 节点数量 | 占比 / 说明 |
| ---: | :--- | ---: | :--- |
| 1 | `SpriteObjectData` | 9,982 | 34.2% |
| 2 | `SingleNodeObjectData` | 6,243 | 21.4%（空挂点/容器节点） |
| 3 | `TextObjectData` | 6,008 | 20.6%（TTF/系统字文本） |
| 4 | `ButtonObjectData` | 2,537 | 8.7% |
| 5 | `ImageViewObjectData` | 1,900 | 6.5%（含九宫格） |
| 6 | `PanelObjectData` | 1,459 | 5.0%（Layout 容器/裁剪/背景色） |
| 7 | `GameNodeObjectData` / `GameLayerObjectData` | 886 / 6 | 根节点类型（序列化时归一为 `NodeObjectData`） |
| 8 | `ProjectNodeObjectData` | 337 | 分布在 75 个文件中（嵌套子 CSD 引用） |
| 9 | `TextBMFontObjectData` | 304 | 位图字体 |
| 10 | `ScrollViewObjectData` | 137 | 滚动容器 |
| 11 | `LoadingBarObjectData` | 97 | 进度条 |
| 12 | `TextFieldObjectData` | 40 | 输入框 |
| 13 | `ParticleObjectData` | 38 | 粒子节点（首期只读保留 + 正常导出） |
| 14 | `ListViewObjectData` | 37 | 列表容器 |
| 15 | `CheckBoxObjectData` | 26 | 复选框 |
| 16 | `PageViewObjectData` | 23 | 翻页容器 |
| 17 | `SliderObjectData` | 13 | 滑动条 |
| 18 | `TextAtlasObjectData` | 1 | 数字图集标签 |

- **`CustomClassName` 出现次数：0 次**。全部为封闭、可枚举的官方标准控件（项目中约 17 处 `ccui.RichText` 均在 JS 代码运行时创建，不在 CSD 内）。
- **时间轴动画 (`<Timeline>`)：仅 5 个文件使用**（`eventA/eventDialog.csd`、`eventB/eventDialog.csd`、`saleEvent/saleDialog.csd`、`reward/rewardInvite.csd`、`reward/rewardLevel.csd`），其余 887 个文件的 `<Animation Duration="0" Speed="1.0000" />` 均为空壳。
  - **结论**：编辑器 GUI 首期**不需要开发时间轴动画编辑面板**，仅需在 `csd2csb` CLI 导出时完整保留这 5 个文件的时间轴序列化能力。

#### (2) 高频属性与子标签分布
- **核心属性（约 60 个）**：
  - 基础标识：`Name`, `ActionTag`, `Tag`, `IconVisible`, `ctype`, `UserData`, `Visible`, `Alpha`, `TouchEnable`, `CascadeColorEnabled`, `CascadeOpacityEnabled`
  - 几何与变换：`Position`, `Scale`, `AnchorPoint`, `Size`, `RotationSkewX`, `RotationSkewY`, `FlipX`, `FlipY`
  - 布局与适配 (`LayoutComponent`)：`LeftMargin`, `RightMargin`, `TopMargin`, `BottomMargin`, `PositionPercentXEnabled`, `PositionPercentYEnabled`, `PrePosition`, `PreSize`, `PercentWidthEnable(d)`, `PercentHeightEnable(d)`, `HorizontalEdge`, `VerticalEdge`, `StretchWidthEnable`, `StretchHeightEnable`
  - 九宫格：`Scale9Enable`, `Scale9Width`, `Scale9Height`, `Scale9OriginX`, `Scale9OriginY`, `LeftEage`, `RightEage`, `TopEage`, `BottomEage`
  - 文本样式：`FontSize`, `LabelText`, `HorizontalAlignmentType`, `VerticalAlignmentType`, `IsCustomSize`, `OutlineEnabled`, `OutlineSize`, `OutlineColor`, `ShadowEnabled`, `ShadowOffsetX`, `ShadowOffsetY`, `ShadowColor`, `FontResource`
  - 容器与控件专属：`ClipAble`, `BackColorAlpha`, `ColorAngle`, `ComboBoxIndex`, `ScrollDirectionType`, `IsBounceEnabled`, `InnerNodeSize`, `ButtonText`, `ProgressInfo`, `PlaceHolderText`, `MaxLengthEnable`, `MaxLengthText`, `InnerActionSpeed`, `CustomSizeEnabled`
- **高频资源子标签**：`<FileData>`, `<NormalFileData>`, `<PressedFileData>`, `<DisabledFileData>`, `<FontResource>`, `<LabelBMFontFile_CNB>`, `<ImageFileData>`, `<NormalBackFileData>` 等。

---

### 2. 引擎 CSD → CSB 序列化源码可复用性核查
对 `engine/frameworks/cocos2d-x/cocos/editor-support/cocostudio/` 下的序列化源码进行了逐函数静态扫描：

1. **主入口 `FlatBuffersSerialize::serializeFlatBuffersWithXMLFile`**（`FlatBuffersSerialize.cpp:152`）
   - 使用 `tinyxml2::XMLDocument` 解析 `.csd` XML。
   - 分别调用 `createNodeAction`（动画）、`createNodeTree`（节点树）、`createAnimationInfo`（动画列表）。
   - 汇总 `_textures`（引用的 `.plist` 图集列表）和 `_texturePngs`，调用 `CreateCSParseBinary` 生成二进制并写出 `.csb`。
2. **各控件 `Reader::createOptionsWithFlatBuffers`**（共 12,869 行 `WidgetReader/*/*.cpp`）
   - 全量扫描全部 `createOptionsWithFlatBuffers(const tinyxml2::XMLElement*, flatbuffers::FlatBufferBuilder*)` 函数体：
   - **0 处调用 `Director::getInstance()`**
   - **0 处调用 `SpriteFrameCache::getInstance()`**
   - **0 处调用 `Widget::create()` 或任何 OpenGL / 渲染接口**
   - 运行时节点实例化都在 `createNodeWithFlatBuffers` / `setPropsWithFlatBuffers` 中，与 XML→FlatBuffers 函数完全分离。
3. **重要历史注意事项**
   - `CSParseBinary_generated.h` 是引擎实际使用的 FlatBuffers schema 头文件（注意：`fbs-files/CSParseBinary.fbs` 与生成头在 `TextOptions.isLocalized` 等字段顺序上存在历史差异，**必须直接编译链接项目的 `CSParseBinary_generated.h`，绝不能用系统 `flatc` 重新生成头文件**）。
   - `PointFrame` 的 Builder 方法在头文件中拼写为 `add_postion()`（少一个 `i`），复用原生头文件与 `FlatBuffersSerialize.cpp` 可天然对齐。

---

## 三、 技术栈选型与系统架构（2026-11-30 定型：纯原生 C++17 + Qt 6）

### 1. 方案对比与架构演进结论
在评估并对比了 `Electron + H5 引擎内嵌` 与 `纯原生 C++17 + Qt 6` 后，最终拍板采用**与原版 Cocos Studio 同宗的纯原生 C++ 桌面架构**：

> **C++17 + Qt 6 Widgets / Docking（主工作台） + 原生按需渲染视口 (`SceneViewport`) + 进程内静态链接 `csd2csb_lib`（导出与静态检查）**

#### 核心理由
1. **彻底消除 H5 预览编译卡顿与多实例内存膨胀**：不再通过「写盘 → 编译 CSB → iframe 同步 XHR 加载」绕弯，中央视口直接读取内存中的 `SceneNode` 树按需绘制（静止时 0% CPU/GPU，拖拽节点 `< 0.5ms` 满帧 120fps 跟手）。
2. **复刻原版 Cocos Studio v3.10 交互与可停靠布局**：基于 `QMainWindow` + `QDockWidget` 原生停靠体系；默认「推荐布局」为左上「控件」+ 左下「资源」常驻、中下「对象结构」与「输出与静态检查」并排、右侧强类型「属性」分组面板，并保留「经典 Cocos Studio 布局（对象结构 | 控件 Tab 化）」预设；所有面板可自由拖拽 / Tab 合并 / 浮动，退出时记忆布局与窗口尺寸。
3. **纯净节点树与结构化属性分离**：`csdstudio_core` 将 XML 里的 `<Position>`、`<Size>`、`<AnchorPoint>`、`<CColor>`、`<FileData>` 等属性子标签聚合进 `SceneNode` 模型，左侧树只展示纯净控件层级，右侧按控件 `ctype` 动态展示专属编辑器，底层通过字节级原位替换（In-place Byte Patch）写回 `.csd`。
4. **全 C++ 进程内零开销打通阶段 1 资产**：编辑器直接链接 `csd2csb_lib`，进程内毫秒级导出 `.csb` 并实时运行 `CsdLinter` 静态检查。

---

## 四、 仓库目录结构

```text
csdstudio/
├── CMakeLists.txt            # 根 CMake：统一构建 csd2csb_lib / csd2csb / csdstudio_core / CSD Studio / tests
├── README.md                 # 项目说明与快速上手
├── docs/
│   ├── research-and-plan.md  # 本调研与架构文档
│   └── csd2csb-verification.md
├── csd2csb/                  # [阶段 1] Mac 原生 CSD -> CSB C++ 序列化库与 CLI
├── src/
│   ├── core/                 # [阶段 2] csdstudio_core：原位 XML 引擎、纯净 SceneNode 模型、UndoStack
│   ├── renderer/             # [阶段 2] 图集 Plist / 散图 / TTF / BMFont / 子 CSD 缓存
│   └── app/                  # [阶段 2] Qt 6 五区停靠主窗口、SceneViewport 画布与五大面板
└── tests/                    # C++ 核心层与 N 个真实 CSD 回归测试
```

---

## 五、 分阶段实施路线图

### 阶段 1：`csd2csb` Mac 原生编译器（已完成）
- 独立 CMake 工程编译出 `csd2csb` CLI，复用引擎原生 `CSParseBinary_generated.h` 与 17 类 `WidgetReader` 的纯 XML → FlatBuffers 序列化路径（零 `Director` / `SpriteFrameCache` / OpenGL 依赖）。
- 拆分为 `csd2csb_lib` 静态库供编辑器进程内直接调用；`CsdLinter` 支持磁盘文件与内存字符串双重检查。
- 全量回归：`studioWorkspace/cocosstudio` 全部 `.csd` 转换并与 `studioWorkspace/res` 现有 `.csb` 深度比对通过。

### 阶段 2：`CSD Studio` 原生 Qt 6 工作台（里程碑 1 & 2 已完成）
- ✅ **核心引擎 `csdstudio_core`**：字节级原位 XML 引擎、纯净 `SceneNode` 聚合模型、可合并拖拽的 `UndoStack`；N 个 `.csd` / N 个场景节点解析与无损往返测试通过。
- ✅ **可停靠工作台**：控件库与资源目录树常驻左栏、对象结构与输出/静态检查并排于底部、多文档标签栏、标尺画布、强类型属性检查器；`视图 → 窗口布局` 提供推荐/经典两套预设，自定义布局自动记忆。
- ✅ **交互画布**：点击拾取、拖拽移动（同步 `LayoutComponent` 边距与 `PrePosition`）、8 控制点缩放、方向键微调、智能吸附线、滚轮缩放与空格平移。
- ✅ **原位保存 `⌘S` / 进程内导出 CSB `⌘E`**：保存前后未编辑字节 100% 不变。
- ✅ **节点结构编辑**：控件箱双击创建 17 类控件、层级右键新建/重命名/复制/删除、拖拽重排与跨父移动；结构变更全部走字节级 `BytePatch` 插入/删除并支持逐字节撤销；生成结果已通过 `csd2csb` 引擎序列化验证。
- ⏳ 待补：多选框选、时间轴只读查看、粒子与富文本预览。

### 阶段 3：AI Copilot (`cocos-ui-rebuild`) 与 Bundle 一键打包（规划中）
1. **AI 新建界面向导**：拖入设计稿与散图目录，可视化执行 `cocos_ui.py inventory` → `csi` → `pack_atlas.py` → AI 生成 `layout.json` → `cocos_ui.py build` 生成 `.csd` 并自动在画布打开。
2. **AI 局部精调对话**：选中画布节点或容器，通过自然语言指令批量修改样式或布局约束。
3. **Bundle 构建与诊断面板**：集成 `buildBundles.js` 与 `analyzeBundles.js`，展示增量复用的 ZIP、新生成的 Bundle ID、`asset-catalog.json` 变更以及跨包依赖警告。
