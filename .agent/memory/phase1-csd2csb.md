---
name: phase1-csd2csb
description: csdstudio 阶段 1——独立 macOS 原生 CSD→CSB 编译器 csd2csb 已完成并通过 N 全量回归，含构建命令、验证结论与 --check 防呆规则
metadata:
  type: project
---

# 阶段 1：csd2csb（已完成，2026-11-27）

## 目标与成果

把 engine 引擎里 `FlatBuffersSerialize` + 17 个 `WidgetReader` 从 Cocos2d-x 运行时（Node/GL/Director）解耦，做成独立 macOS CLI，把 `.csd`（Cocos Studio 3.10 XML）编译成运行时 `.csb`（FlatBuffers）。

**全量验证（`studioWorkspace/cocosstudio` master 分支，N 个 `.csd`）：**
- 编译 + `flatbuffers::VerifyCSParseBinaryBuffer`：**N / N** 通过
- 与既有 `.csb` 同路径 N 对，**N / N（97.97%）任意节点/属性完全一致**
- 剩余 15 对差异全部定性为「csd 源与历史 csb 本来就不同步」的真实差异（文案/布局/节点增删/ctype 变化/图片打包节奏），**无一是 csd2csb 的序列化偏差**

## 关键路径

- 可执行：`csd2csb/build/csd2csb`（macOS，-O2，~284 KB）
- 源码：`csd2csb/src/csd2csb.cpp`（单文件自包含，port 引擎序列化）
- 回归：`csd2csb/tests/batch_verify.cjs`（用 `engine/src/bridge/BinaryLoader.js` 的 `Bridge.CSB2Json` 解码，与 res 同路径 csb 深层 diff）
- 文档：`docs/csd2csb-verification.md`
- 引擎依赖：`engine/frameworks/cocos2d-x/` 的 `cocos/editor-support/cocostudio/`（头文件 + 生成的 `CSParseBinary_generated.h` + external 的 tinyxml2/flatbuffers）

## 构建命令

```bash
cd csdstudio/csd2csb
clang++ -std=c++11 -O2 -Wall -Wextra -Wno-unused-parameter \
  -I$COCOS2DX_ROOT/cocos \
  -I$COCOS2DX_ROOT/cocos/editor-support/cocostudio \
  -I$COCOS2DX_ROOT/external \
  -I$COCOS2DX_ROOT/external/tinyxml2 \
  src/csd2csb.cpp $COCOS2DX_ROOT/external/tinyxml2/tinyxml2.cpp \
  -o build/csd2csb
# 回归
node tests/batch_verify.cjs [refRoot]  # 默认 studioWorkspace/res；可传 engine/res 对比另一分支
```

`CMakeLists.txt` 已配套（`ENGINE_ROOT` 可 CACHE 覆盖）。

## 途中修的两个序列化偏差

1. **`Color3B`/`Color4B` 默认 RGB 改为 (0,0,0)**（原错误默认 (255,255,255)）：对齐 `cocos2d::Color3B()`。影响 `Panel` 的 SingleColor/FirstColor/EndColor 未显式写时默认值——修复前把 diff 方向钓反（`expected=0 actual=255`）。
2. **`ProjectNodeReader` 空 `FileData`**：删掉 `npos` 特判，完全复刻官方 `substr(0, pos).append(".csb")`（`npos` 时不是空串而是退化成 `".csb"`）。`thanksDialog.csd` 命中，产物与官方导出一致。

## `--check` 静态防呆（4 条规则，全量审计结果）

| 规则 | 触发 | 现状 |
|---|---|---|
| `RotationSkewMismatch` | RotationSkewX != RotationSkewY | **N 处存量**（CocoStudio 拖拽的万分之几浮点残留），native 克隆该类节点时触发 CCNode.cpp:311 断言卡死，H5 只打日志；不影响编译/展示，属警告 |
| `EmptyProjectNodePath` | ProjectNode 的 FileData Path 为空 | **2 处**（specialEvent、holiday、newYearEvent 的 thanksDialog） |
| `LoadingBarInvalidAttr` | LoadingBar 用 BarEnabled 而非 ProgressInfo | 0 |
| `InnerNodeSizeFloat` | ScrollView/ListView 的 InnerNodeSize Width/Height 含小数点 | 0（Cocos Studio 3.10 C# Int32.Parse 会崩） |

用法：`build/csd2csb --check <input.csd>`（不产产物，不改文件）。

## 硬约束与注意事项

- **与 studioWorkspace / engine 零改动**：本阶段全程未改任何 csd/csb/资源，也未动 git 状态。验证基准是 `studioWorkspace/cocosstudio`（master）与 `studioWorkspace/res` 同仓库同分支。
- 对比参考别用 `engine/res`：它在别的分支（如 rpg）有针对性 patch，直接对比会误报（如 AtlasPage）。
- `csd2csb.cpp` 是纯数据转换，不含 setPropsWithFlatBuffers/createNode（那些要 Node/GL），分类清晰，后续维护只动 `create*Options`。

## 下一步（阶段 2）

Electron + 内嵌 `cocos2d-html5` 画布的可视化预览编辑器（XML 原位修改写回 csd），再集成 `buildBundles.js` 一键打 `remote` bundle。详见 `docs/research-and-plan.md`。