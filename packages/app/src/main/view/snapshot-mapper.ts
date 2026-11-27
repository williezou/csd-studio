/**
 * 视图层（View）——`SnapshotMapper`：把 core 的文档模型映射为 IPC 可传输的
 * JSON 快照（Strategy：解码函数注入）。
 *
 * 职责边界：不修改文档，只做"模型 → DTO"的纯转换。
 */

import type { CsdNode } from '@csdstudio/core';
import type { AttrSnapshot, EditorState, NodeSnapshot } from '../../shared/ipc';

export class SnapshotMapper {
  private readonly decode: (raw: string) => string;

  constructor(decode: (raw: string) => string) {
    this.decode = decode;
  }

  toNode(node: CsdNode): NodeSnapshot {
    const attrs: AttrSnapshot[] = node.attrs.map((attr) => ({
      name: attr.name,
      value: this.decode(attr.rawValue),
      raw: attr.rawValue,
    }));
    return {
      path: node.path,
      name: node.name,
      depth: node.depth,
      attrs,
      children: node.children.map((child) => this.toNode(child)),
    };
  }

  buildState(input: {
    filePath: string | null;
    dirty: boolean;
    canUndo: boolean;
    canRedo: boolean;
    root: CsdNode | null;
    nodeCount: number;
  }): EditorState {
    return {
      filePath: input.filePath,
      dirty: input.dirty,
      canUndo: input.canUndo,
      canRedo: input.canRedo,
      nodeCount: input.nodeCount,
      tree: input.root ? this.toNode(input.root) : null,
    };
  }
}
