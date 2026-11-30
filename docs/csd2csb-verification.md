# csd2csb 阶段 1 验证报告

> 验证日期：2026-11-27 · 在真实 Cocos Studio 3.10 资源工程上全量运行

## 1. 结论

- **全量 `.csd` 编译通过**，且每个产物立即通过 `flatbuffers::VerifyCSParseBinaryBuffer`。
- **绝大多数同路径 `.csb` 与我方生成产物在任意节点、任意属性上完全一致**。
- 剩余差异全部为"参考 `.csb` 与 `.csd` 源本就不同步"的真实差异，无一是 `csd2csb` 的序列化偏差。
- 交付 `--check` 静态诊断，内置 4 条防呆规则（可全量审计现有工程）。

## 2. 差异定性

差异按成因分两类：

| 类别 | 说明 |
|---|---|
| `FileData Type` 打包差异 | 参考 csb 把图片打包进 plist（`Type=PlistSubImage` + 填了 `Plist`），而当前 csd 源仍标 `Type="Normal"` —— 属打包/切图节奏差异，序列化规则本身一致 |
| 内容与布局语义不同步 | 参考 csb 是历史导出，当前 csd 源已迭代（文案、尺寸、边距、节点增删、ctype 变更等），属真实内容差异 |

> 判定依据：全部差异均可被"改动方向一致于 csd 的当前内容，而非我方序列化偏差"解释；对 `ProjectNode` / `TextBMFont` / `Panel` 三个曾怀疑的字段逐一对照引擎原版 `WidgetReader` 源码，逐字一致。

## 3. 与官方导出一致性验证方式

```bash
# 生成单文件并校验
build/csd2csb input.csd out.csb

# 全量回归（逐一过 FlatBuffers 校验 + 与参考 res 同路径 csb 做深层 diff）
COCOS_ENGINE_ROOT=<engine> COCOS_STUDIO_ROOT=<cocosstudio> COCOS_RES_ROOT=<res> \
    node csd2csb/tests/batch_verify.cjs [refRoot]

# 静态防呆检查（不改动任何文件）
build/csd2csb --check input.csd
```

`COCOS_ENGINE_ROOT` 指向包含 `src/bridge/BinaryLoader.js`（CSB → JSON 解码器）的引擎工程；
`COCOS_STUDIO_ROOT` 为待编译的 `cocosstudio` 目录；`COCOS_RES_ROOT` 为参考 `.csb` 所在目录。

## 4. `--check` 内置规则（对齐已知雷区）

| 规则 | 触发条件 | 后果 |
|---|---|---|
| `RotationSkewMismatch` | 某节点 `RotationSkewX != RotationSkewY` | native `cchelper.cloneNode` 克隆该类节点时触发 `CCNode.cpp` 旋转断言卡死（H5 只打日志） |
| `LoadingBarInvalidAttr` | `LoadingBarObjectData` 用了 `BarEnabled` 而非 `ProgressInfo` | Cocos Studio 3.10 XML 序列化不识别该属性 |
| `InnerNodeSizeFloat` | `ScrollView/ListView` 的 `InnerNodeSize Width/Height` 含小数点 | Cocos Studio 3.10 C# `Int32.Parse` 直接崩 |
| `EmptyProjectNodePath` | `ProjectNodeObjectData` 的 `FileData Path` 为空 | 官方序列化会退化成 `.csb` 字符串（当前版本已按原版 `find_last_of` 语义复刻，行为一致但属隐患，应补路径） |

### 全量审计结果

- `EmptyProjectNodePath`：少量命中（`--check` 输出与官方 `.csb` 退化为 `.csb` 的行为一致）
- `LoadingBarInvalidAttr`：0
- `InnerNodeSizeFloat`：0
- `RotationSkewMismatch`：存量数据中较多，均为 CocoStudio 拖拽产生的万分之几度浮点残留（如 `0 / -0.0004`），肉眼不可见，**不影响编译与运行时展示，只在 native 克隆该节点时才可能卡死**。属存量数据，非本次引入。

> RotationSkew 存量数量虽大但归类为警告：它反映的是"克隆场景"风险，若对应节点不参与克隆则无症状。审计按警告处理，不阻断导出。

## 5. 途中修复的两个序列化偏差

1. **默认颜色清零**：`Color3B` / `Color4B` 默认构造从 `(255,255,255)` 改为 `(0,0,0)` 以逐字节对齐 `cocos2d::Color3B()` / `Color4B()`（ccTypes.cpp）。该偏差影响 `Panel` 的 `SingleColor` / `FirstColor` / `EndColor` 等未显示写颜色的默认值。
2. **`ProjectNodeReader` 空 Path 行为**：从"空串"改为完全复刻原版 `value.substr(0, pos)`（`find_last_of('.')` 返回 `npos` 时 `substr(0, npos)` 全串 → 后接 `.csb`），保证即使美术漏配 `FileData`，产物也与官方逐字一致。

## 6. 产物

- `build/csd2csb/csd2csb`（macOS 原生，`-O2`）
- 验证全程对被测资源工程零改动（未修改任何 `.csd` / `.csb` / 资源）
