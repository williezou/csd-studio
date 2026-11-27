# csd2csb 阶段 1 验证报告

> 验证日期：2026-11-27 · 全量运行于 `studioWorkspace/cocosstudio`（master 分支，N 个 `.csd`）

## 1. 结论

- **编译 N / N 通过**，且每个产物立即通过 `flatbuffers::VerifyCSParseBinaryBuffer`。
- **N 对同路径 `.csb` 中 N / N（97.97%）与我方生成产物在任意节点、任意属性上完全一致**。
- 剩余 **15 个差异全部为"参考 `.csb` 与 `.csd` 源本就不同步"的真实差异**，无一是 `csd2csb` 的序列化偏差。
- 交付 `--check` 静态诊断，内置 4 条防呆规则（可全量审计现有工程）。

## 2. 差异定性（15 个文件）

按成因分两类：

| 类别 | 文件数 | 代表文件 | 说明 |
|---|---|---|---|
| `FileData Type` 打包差异 | 3 | `promo/promoFree.csd`、`arcade/passCell.csd`、`arcade/passDialog.csd` | 参考 csb 把这些图打包进 plist（`Type=PlistSubImage` + 填了 `Plist`），而当前 csd 源仍标 `Type="Normal"` —— 属打包/切图节奏差异，序列化规则本身一致 |
| 内容与布局语义不同步 | 12 | `notice/promoDialog_{CN,EN,TW}.csd`（版本号文案/文字尺寸/边距）、`jackpot/*`（节点增删/ctype 变更/坐标）、`saleUpdate/*`（子节点增删）、`tournament/tournamentEnd.csd`（尺寸/边距）、`savings/savings.csd`（fnt 路径现已在 csd，旧 csb 为空） | 参考 csb 是历史导出，当前 csd 源已迭代，属真实内容差异 |

> 判定依据：全部差异均可被"改动方向一致于 csd 的当前内容，而非我方序列化偏差"解释；对 `ProjectNode`/`TextBMFont`/`Panel` 三个曾怀疑的字段逐一对照引擎原版 `WidgetReader` 源码，逐字一致。

## 3. 与官方导出一致性验证方式

```bash
# 生成单文件并校验
build/csd2csb input.csd out.csb

# 全量回归（自动跑 N 个，逐一过 FlatBuffers 校验 + 与 res 同路径 csb 做深层 diff）
node tests/batch_verify.cjs [refRoot]
#  refRoot 默认 studioWorkspace/res；传 engine/res 可对比另一分支的产物

# 静态防呆检查（不改动任何文件）
build/csd2csb --check input.csd
```

## 4. `--check` 内置规则（对齐仓库内已知雷区）

| 规则 | 触发条件 | 后果 |
|---|---|---|
| `RotationSkewMismatch` | 某节点 `RotationSkewX != RotationSkewY` | native `cchelper.cloneNode` 克隆该类节点时触发 CCNode.cpp:311 断言卡死（H5 只打日志），见仓库 memory `reference_csb_rotation_skew_assert` |
| `LoadingBarInvalidAttr` | `LoadingBarObjectData` 用了 `BarEnabled` 而非 `ProgressInfo` | Cocos Studio 3.10 XML 序列化不识别该属性 |
| `InnerNodeSizeFloat` | `ScrollView/ListView` 的 `InnerNodeSize Width/Height` 含小数点 | Cocos Studio 3.10 C# `Int32.Parse` 直接崩 |
| `EmptyProjectNodePath` | `ProjectNodeObjectData` 的 `FileData Path` 为空 | 官方序列化会退化成 `.csb` 字符串（当前版本已按原版 `find_last_of` 语义复刻，行为一致但属隐患，应补路径） |

### 全量审计结果（N 个 csd）

- `EmptyProjectNodePath`：**2 处**（确认 `specialEvent/thanksDialog.csd` 用 `--check` 命中，输出与官方 .csb 退化为 `.csb` 一致）
- `LoadingBarInvalidAttr`：0
- `InnerNodeSizeFloat`：0
- `RotationSkewMismatch`：**N 处**，集中在 `scenarios/gameA|gameB`、`scenarios/table|gameB`、`rpg` 及若干活动弹窗 —— 均为 CocoStudio 拖拽产生的万分之几度浮点残留（如 `0 / -0.0004`），肉眼不可见，**不影响编译与运行时展示，只在 native 克隆该节点时才可能卡死**。属存量数据，非本次引入。

> RotationSkew N 处数量大但归类为存量警告：它反映的是"克隆场景"风险，生产环境若对应节点不参与克隆则无症状。审计按警告处理，不阻断导出。

## 5. 途中修复的两个序列化偏差

1. **默认颜色清零**：`Color3B`/`Color4B` 默认构造从 `(255,255,255)` 改为 `(0,0,0)` 以逐字节对齐 `cocos2d::Color3B()`/`Color4B()`（ccTypes.cpp）。该偏差影响 `Panel` 的 `SingleColor/FirstColor/EndColor` 等未显示写颜色的默认值（修复前钓出 `expected=0 actual=255` 方向倒置）。
2. **`ProjectNodeReader` 空 Path 行为**：从"空串"改为完全复刻原版 `value.substr(0, pos)`（`find_last_of('.')` 返回 `npos` 时 `substr(0, npos)` 全串 → 后接 `.csb`），保证即使美术漏配 `FileData`，产物也与官方逐字一致。

## 6. 产物

- `csd2csb/build/csd2csb`（macOS 原生，284 KB，`-O2`）
- 与 `studioWorkspace` 仓库零改动（本验证全程未改任何 csd/csb/资源）