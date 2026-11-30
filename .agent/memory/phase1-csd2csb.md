---
name: phase1-csd2csb
description: csdstudio 阶段 1——独立 macOS 原生 CSD→CSB 编译器 csd2csb 已完成并通过真实工程全量回归，含构建命令、验证结论与 --check 防呆规则
metadata:
  type: project
---

# 阶段 1：csd2csb（已完成，2026-11-27）

## 目标与成果

把 cocos2d-x 引擎里 `FlatBuffersSerialize` + 17 个 `WidgetReader` 从 Cocos2d-x 运行时（Node/GL/Director）解耦，做成独立 macOS CLI，把 `.csd`（Cocos Studio 3.10 XML）编译成运行时 `.csb`（FlatBuffers）。

**全量验证（真实 Cocos Studio 3.10 工程）：**
- 编译 + `flatbuffers::VerifyCSParseBinaryBuffer`：**全部通过**
- 与既有 `.csb` 做同路径基准比对，**凡两侧同步的文件均任意节点/属性完全一致**
- 剩余少量差异全部定性为「csd 源与历史 csb 本来就不同步」的真实差异（文案/布局/节点增删/ctype 变化/图片打包节奏），**无一是 csd2csb 的序列化偏差**

## 关键路径

- 可执行：`csd2csb/build/csd2csb`（macOS，Release）
- 源码：`csd2csb/include/csd2csb/` + `csd2csb/src/`（按面向对象职责拆分为 `CsdSerializer`、`TimelineSerializer`、`CsdLinter` 及 `IOptionsReader -> NodeOptionsReader -> WidgetOptionsReader -> LayoutOptionsReader` 继承体系）
- 回归：`csd2csb/tests/batch_verify.cjs`（用 `COCOS_ENGINE_ROOT/src/bridge/BinaryLoader.js` 暴露的 CSB2Json 解码，与 `COCOS_RES_ROOT` 同路径 csb 深层 diff）
- 文档：`docs/csd2csb-verification.md`
- 引擎依赖：cocos2d-x 的 `cocos/editor-support/cocostudio/`（头文件 + 生成的 `CSParseBinary_generated.h` + external 的 tinyxml2/flatbuffers）；所需子集已内置到本仓库 `third_party/cocos2d-x/`

## 构建命令

```bash
cmake -S csd2csb -B csd2csb/build && cmake --build csd2csb/build -j
# 回归
COCOS_ENGINE_ROOT=<engine> COCOS_STUDIO_ROOT=<cocosstudio> COCOS_RES_ROOT=<res> node csd2csb/tests/batch_verify.cjs [refRoot]
```

`CMakeLists.txt` 已配套（`COCOS2DX_ROOT` 可 CACHE 覆盖；默认使用内置 `third_party/cocos2d-x/`）。

## 途中修的两个序列化偏差

1. **`Color3B`/`Color4B` 默认 RGB 改为 (0,0,0)**（原错误默认 (255,255,255)）：对齐 `cocos2d::Color3B()`。影响 `Panel` 的 SingleColor/FirstColor/EndColor 未显式写时默认值——修复前把 diff 方向钓反（`expected=0 actual=255`）。
2. **`ProjectNodeReader` 空 `FileData`**：删掉 `npos` 特判，完全复刻官方 `substr(0, pos).append(".csb")`（`npos` 时不是空串而是退化成 `".csb"`）。`thanksDialog.csd` 命中，产物与官方导出一致。

## `--check` 静态防呆（4 条规则，全量审计结果）

| 规则 | 触发 | 现状 |
|---|---|---|
| `RotationSkewMismatch` | RotationSkewX != RotationSkewY | **存量中较多**（CocoStudio 拖拽的万分之几浮点残留），native 克隆该类节点时触发 CCNode.cpp:311 断言卡死，H5 只打日志；不影响编译/展示，属警告 |
| `EmptyProjectNodePath` | ProjectNode 的 FileData Path 为空 | **少量命中**（均为历史活动工程，产物与官方导出一致） |
| `LoadingBarInvalidAttr` | LoadingBar 用 BarEnabled 而非 ProgressInfo | 0 |
| `InnerNodeSizeFloat` | ScrollView/ListView 的 InnerNodeSize Width/Height 含小数点 | 0（Cocos Studio 3.10 C# Int32.Parse 会崩） |

用法：`build/csd2csb --check <input.csd>`（不产产物，不改文件）。

## 硬约束与注意事项

- **对被测工程零改动**：本阶段全程未改任何 csd/csb/资源，也未动其 git 状态。验证基准是同一工作区的 `cocosstudio` 与 `res` 目录。
- 对比参考应使用与 CSD 源同步的 `res`：若参考 `.csb` 来自另一分支或经过针对性 patch，直接对比会产生误报。
- `csd2csb.cpp` 是纯数据转换，不含 setPropsWithFlatBuffers/createNode（那些要 Node/GL），分类清晰，后续维护只动 `create*Options`。

## 下一步（阶段 2）

Electron + 内嵌 `cocos2d-html5` 画布的可视化预览编辑器（XML 原位修改写回 csd），再集成 `buildBundles.js` 一键打 `remote` bundle。详见 `docs/research-and-plan.md`。