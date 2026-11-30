# CSD Studio 项目记忆索引

- [阶段 1：csd2csb](phase1-csd2csb.md) — 独立 macOS 原生 CSD→CSB 编译器已完成，N/N 编译通过、N/N 与既有 csb 100% 一致，含构建/回归命令、`--check` 防呆规则与已修偏差
- [阶段 2：Qt 6 原生工作台](phase2-workbench.md) — 已废弃 Electron/TS 方案，切换为纯 C++17 + Qt 6 原生桌面架构，Cocos Studio v3.10 风格可停靠布局（推荐/经典双预设 + 布局记忆）、纯净节点树、强类型属性面板、原生按需画布、控件拖拽上画布新建节点与节点结构编辑（新建/复制/删除/拖拽重排，全部逐字节可撤销）
