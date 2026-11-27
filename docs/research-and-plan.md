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

## 三、 技术栈选型与系统架构

### 1. 方案对比结论
在综合评估了 `Qt Widgets/QML`、`AppKit/SwiftUI`、`Tauri`、`Flutter` 与 `Electron` 后，针对**“AI Skill 驱动 + 实时预览 + 导出 CSB + 构建 Bundle”**场景，选定：

> **Electron + React + TypeScript（主框架） + Cocos2d-HTML5（内嵌渲染画布） + 独立 C++ CLI（`csd2csb` 导出器）**

#### 核心理由
1. **与现有工具链 100% 同构**：`engine` 的 `buildTools/`（Bundle 打包与依赖分析）、`src/bridge/BinaryLoader.js`（CSB 解码器）、`tools/cocos/csb_patch_reference/verify_roundtrip.cjs` 全部是 Node.js/JS，Electron 主进程可直接调用。
2. **AI 与 Skill 集成零阻力**：在 TypeScript 中调度 `cocos-ui-rebuild`（Python 脚本 `cocos_ui.py` / `pack_atlas.py` + LLM 多模态调用）并提供流式 Copilot 交互界面，开发效率远高于 C++/Qt。
3. **复用项目真实 `cocos2d-html5` 运行时做画布渲染**：无需在 Qt 或 AppKit 中从零手写 Cocos 坐标系、锚点、九宫格、BMFont 和 `LayoutComponent` 百分比计算，直接在渲染进程运行项目现有的 `frameworks/cocos2d-html5` 与 `BCBridge.loadCSBScene`。
4. **C++ CLI 独立解耦**：最核心的 `.csd → .csb` 转换由独立 C++ 命令行 `csd2csb` 承担，既能被 Electron 保存时毫秒级调用，也能被 `cocos-ui-rebuild` skill 或 CI 脚本独立在终端调用。

### 2. 总体架构图

```
┌─────────────────────────────────────────────────────────────────────────┐
│                    csdstudio (Electron + React + TS)                  │
│                                                                         │
│  ┌──────────────┐   ┌───────────────────────────────┐  ┌─────────────┐  │
│  │ 左侧面板      │   │ 中央工作区                     │  │ 右侧面板     │  │
│  │ - 节点树      │   │  ┌─────────────────────────┐  │  │ - 属性检查器 │  │
│  │ - 图集/资源库 │   │  │ SVG Gizmo 交互蒙层       │  │  │ - 布局/九宫格│  │
│  │ - AI Copilot │   │  │ (框选/拖拽手柄/吸附参考线)│  │  │ - 字体与描边 │  │
│  │   新建与精调  │   │  ├─────────────────────────┤  │  └─────────────┘  │
│  └──────────────┘   │  │ Cocos2d-HTML5 WebGL 画布 │  │                   │
│                     │  │ (真实运行 ccs.load 渲染)  │  │                   │
│                     │  └─────────────────────────┘  │                   │
│                     └───────────────────────────────┘                   │
└─────────┬──────────────────────────┬──────────────────────────┬─────────┘
          │                          │                          │
          ▼                          ▼                          ▼
┌───────────────────┐      ┌───────────────────┐      ┌───────────────────┐
│ 1. AI & CSD 管线   │      │ 2. 原生 CSB 编译器 │      │ 3. Bundle 管线     │
│ - XML 原位 Patch   │      │ - csd2csb (C++)   │      │ - buildTools/    │
│ - cocos_ui.py     │      │ - 复用引擎原生     │      │   buildBundles.js │
│   (inventory/csi/ │      │   FlatBuffers     │      │ - analysisBundles │
│    build/check)   │      │   Serialize       │      │ - asset-catalog.json   │
│ - pack_atlas.py   │      │ - roundtrip 校验   │      │   增量更新         │
└───────────────────┘      └───────────────────┘      └───────────────────┘
```

---

## 四、 分阶段实施路线图（预计 4–7 周）

### 阶段 1：`csd2csb` Mac 原生命令行工具与全量回归（第 1–2 周）
- **目标**：脱离 OpenGL 与 Cocos 运行时窗口，在 Mac 上独立编译出 `csd2csb` CLI，并通过 `studioWorkspace` N 个 `.csd` 的全量转换验证。
- **关键任务**：
  1. 在 `csdstudio/csd2csb/` 下建立 CMake 工程，引入或桥接 `tinyxml2`、`flatbuffers`、`CSParseBinary_generated.h`、`FlatBuffersSerialize` 及 17 类 `WidgetReader` 的 `createOptionsWithFlatBuffers` 实现。
  2. 剥离运行时 `Node/Widget` 实例化依赖，仅保留纯 XML → FlatBuffers 序列化路径。
  3. 编写批量回归测试脚本：对 `studioWorkspace/cocosstudio` 下全部 `.csd` 执行转换，使用 `engine` 的 `BinaryLoader.js` / `verify_roundtrip.cjs` 与现有 `.csb` 对比节点树、属性、图集引用与时间轴。
  4. 内置导出前静态检查（或串联 `cocos_ui.py check`）：拦截 `BarEnabled`、`InnerNodeSize` 浮点数、`rotationSkewX != Y` 等不兼容写法。
  5. 将 `csd2csb` 接入 `cocos-ui-rebuild` skill。

### 阶段 2：Electron 核心工作台（预览 + 精调 + 原位保存）（第 3–5 周）
- **目标**：可视化打开 `.csd`，所见即所得微调节点位置与属性，原位保存并一键导出 `.csb`。
- **关键任务**：
  1. 初始化 Electron + Vite + React + TypeScript 工程，支持配置 `studioWorkspace` 与 `engine` 路径映射。
  2. 实现 **CSD XML 原位读写引擎 (In-place XML Patcher)** 與 Undo/Redo 命令栈，确保未修改的属性、未知标签、属性顺序 100% 原样保留。
  3. 嵌入 `cocos2d-html5` 渲染画布，叠加 SVG Gizmo 交互层（点击拾取、拖拽移动、锚点/尺寸手柄、对齐参考线、缩放平移）。
  4. 实现节点树面板（显隐、锁定、层级拖拽、增删复制）与 17 类控件的高频属性面板。
  5. 打通 `Cmd+S`（原位保存 `.csd` + 校验）与 `Cmd+E`（调用 `csd2csb` + `pack_atlas.py` 导出到 `engine/res` 并热刷新画布）。

### 阶段 3：AI Copilot (`cocos-ui-rebuild`) 与 Bundle 一键打包（第 6–7 周）
- **目标**：在编辑器内闭环完成从“设计稿散图”到“热更 Bundle”的全流程。
- **关键任务**：
  1. **AI 新建界面向导**：拖入设计稿与散图目录，可视化执行 `cocos_ui.py inventory` → `csi` → `pack_atlas.py` → AI 生成 `layout.json` → `cocos_ui.py build` 生成 `.csd` 并自动在画布打开。
  2. **AI 局部精调对话**：选中画布中的节点或容器，通过自然语言指令批量修改样式或布局约束。
  3. **Bundle 构建与诊断面板**：集成 `buildBundles.js` 与 `analyzeBundles.js`，展示增量复用的 ZIP、新生成的 Bundle ID、`asset-catalog.json` 变更以及跨包依赖警告。

---

## 五、 仓库目录结构规划

```text
csdstudio/
├── README.md                 # 项目说明与快速上手
├── docs/
│   └── research-and-plan.md  # 本调研与立项文档
├── csd2csb/                  # [阶段 1] Mac 原生 CSD -> CSB C++ 命令行编译器
│   ├── CMakeLists.txt
│   ├── src/
│   └── tests/                # N 个 CSD 全量转换与 BinaryLoader 往返校验脚本
├── packages/                 # [阶段 2-3] Electron + React + TS 编辑器工作台
│   ├── main/                 # Electron 主进程（文件读写、CLI 调度、AI/Bundle 管线）
│   ├── renderer/             # React 界面 + SVG Gizmo + 属性面板
│   └── preview-runtime/      # 内嵌 cocos2d-html5 预览宿主
└── scripts/                  # 辅助构建与验证脚本
```
