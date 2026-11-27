# CSD Studio

面向 `engine` / `studioWorkspace` 的 macOS AI 驱动型 Cocos Studio UI 工作台与 `CSD → CSB → Bundle` 工具链。

## 核心工作流

1. **AI 生成初版 (`cocos-ui-rebuild`)**：根据设计稿与散图生成 `.csi` 图集与初版 `.csd` 文件。
2. **可视化预览与精调**：基于 Electron + 内嵌 `cocos2d-html5` 画布实时预览，支持拖拽、缩放、对齐与高频属性编辑，采用 **XML 原位修改** 写回 `.csd`（不丢任何属性）。
3. **原生 CSB 导出 (`csd2csb`)**：复用 cocos2d-x `FlatBuffersSerialize` 与 `CSParseBinary_generated.h` 的独立 macOS C++ CLI，直接将 `.csd` 编译为运行时 `.csb`。
4. **一键构建 Bundle**：联动 `engine/buildTools` 完成 `remote` 增量打包、依赖检查与 `asset-catalog.json` 更新。

## 文档与目录

- [调研与立项方案](docs/research-and-plan.md)：包含 `studioWorkspace` N 个 `.csd` 的全量扫描数据、引擎序列化可复用性分析、技术栈选型与三阶段实施路线图。
- [csd2csb 阶段 1 验证报告](docs/csd2csb-verification.md)：N 个 `.csd` 全量编译 + FlatBuffers 校验 + 与既有 `.csb` 深层比对结论，及 `--check` 防呆规则 diff 明细。
- `csd2csb/`：macOS 原生 `CSD → CSB` C++ 命令行编译器（阶段 1）。

## csd2csb 快速用法

```bash
# 构建编译器（默认查找同级目录 ../engine）
cmake -S csd2csb -B csd2csb/build && cmake --build csd2csb/build
# 编译单个文件（输出即通过 FlatBuffers 校验）
csd2csb/build/csd2csb input.csd out.csb
# 静态防呆检查（不产生产物）
csd2csb/build/csd2csb --check input.csd
# 全量回归：编译 ../studioWorkspace/cocosstudio 全部 csd 并与 ../studioWorkspace/res 同路径 csb 深层 diff
node csd2csb/tests/batch_verify.cjs [refRoot]
```

当前状态：N/N 编译通过；N 对同路径 `.csb` 中 N 对 100% 一致；剩余 15 对差异均为既有 `.csd` 与历史 `.csb` 的源内容不同步（详见验证报告）。
