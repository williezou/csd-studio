/**
 * 模型层（Model）——`CsdDocument`：CSD 文档的不可变聚合根。
 *
 * 文档是**值语义**（不可变）：一次编辑产出新实例，旧实例不变，天然契合
 * Undo/Redo 的快照式重放。查询（按文档序路径定位、遍历）是模型自身的职责；
 * 语义编辑（改属性、撤销）由 controller 编排，字节改写由 view 完成。
 *
 * 节点身份用 **文档序索引路径**（`number[]`）而非 Name 查找，因为真实 CSD 中
 * 存在重复的 Name / ActionTag。
 */

import type { CsdNode, LexicalMeta } from './types.ts';

export class CsdDocument {
  /** 原始字节文本（UTF-8 解码后的 JS 字符串），编辑时作为 splice 基底。 */
  readonly source: string;
  readonly root: CsdNode | null;
  readonly meta: LexicalMeta;
  /** 文档序节点总数。 */
  readonly nodeCount: number;

  constructor(source: string, root: CsdNode | null, meta: LexicalMeta, nodeCount: number) {
    this.source = source;
    this.root = root;
    this.meta = meta;
    this.nodeCount = nodeCount;
  }

  /** 按文档序索引路径定位节点；根为 `[]`。 */
  findNode(path: number[]): CsdNode | null {
    if (!this.root) return null;
    if (path.length === 0) return this.root;
    let cur = this.root;
    for (const idx of path) {
      if (idx < 0 || idx >= cur.children.length) return null;
      cur = cur.children[idx];
    }
    return cur;
  }

  /** 判断某个路径是否存在。 */
  hasNode(path: number[]): boolean {
    return this.findNode(path) !== null;
  }

  /** 深度优先遍历所有节点（文档序）。 */
  walk(fn: (node: CsdNode) => void): void {
    if (!this.root) return;
    const visit = (n: CsdNode): void => {
      fn(n);
      for (const c of n.children) visit(c);
    };
    visit(this.root);
  }
}
