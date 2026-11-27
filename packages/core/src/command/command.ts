/**
 * 命令层——命令模式（Command）：把每次编辑封装成可撤销 / 可重做的对象。
 *
 * 命令持有 `apply(doc) -> doc` 与其逆操作 `unapply`。命令本身无状态偏移缓存：
 * apply / unapply 都在**当前文档**上按 path 重新定位节点，再现场计算替换，
 * 从而避免"属性值长度变化导致后续偏移漂移"。
 *
 * 合并语义：命令可声明 `mergeableWith`（如"连续输入数字"），栈在 push 时
 * 若与栈顶可合并，则折叠成一条，避免撤销时一字符一步。
 */

import type { CsdDocument } from '../model/document.ts';

export interface Command {
  /** 人类可读描述，供 UI 显示 "撤销：修改 LabelText"。 */
  readonly label: string;
  /** 前向应用，返回新文档。 */
  apply(doc: CsdDocument): CsdDocument;
  /** 逆向应用，返回新文档。 */
  unapply(doc: CsdDocument): CsdDocument;
  /** 与栈顶命令是否可合并（按顺序：新命令在前参数）。 */
  mergeableWith?(other: Command): boolean;
}

function merged(a: Command, b: Command): Command {
  // 顺序：先 a 后 b（a 是旧栈顶，b 是新命令）。
  return {
    label: a.label,
    apply: (doc) => b.apply(a.apply(doc)),
    unapply: (doc) => a.unapply(b.unapply(doc)),
  };
}

export { merged };
