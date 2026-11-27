/**
 * 视图层（View）——`AttributeManipulator`：给定节点/属性，产出最小字节替换。
 *
 * 只做字节算术，不缓存偏移；值编码交给 Strategy（`AttributeEncoder`）。
 * 关键区分：
 *  - `setValue`：传入**业务值**，需按编码策略转义。
 *  - `setRaw`：直接写回**原始字节**，用于撤销还原（绝不再编码，避免实体二次编码）。
 */

import type { Attr, CsdNode, Replacement } from '../model/types.ts';
import type { AttributeEncoder } from '../codec/attribute-codec.ts';

export class AttributeManipulator {
  private readonly codec: AttributeEncoder;

  constructor(codec: AttributeEncoder) {
    this.codec = codec;
  }

  /** 修改属性值（保留引号风格），值为业务值（需编码）。 */
  setValue(attr: Attr, value: string): Replacement {
    return { start: attr.valueStart, end: attr.valueEnd, text: this.codec.encode(value) };
  }

  /** 直接写回原始文本（不编码），用于撤销还原。 */
  setRaw(attr: Attr, raw: string): Replacement {
    return { start: attr.valueStart, end: attr.valueEnd, text: raw };
  }

  /** 新增属性：追加到属性列表末尾（若元素自闭合则在 `/>` 前）。 */
  append(node: CsdNode, name: string, value: string): Replacement {
    const encoded = this.codec.encode(value);
    if (node.attrs.length > 0) {
      const last = node.attrs[node.attrs.length - 1];
      return { start: last.quoteEnd, end: last.quoteEnd, text: ` ${name}="${encoded}"` };
    }
    const tagEnd = node.openStart + 1 + node.name.length; // `<Name`
    return { start: tagEnd, end: tagEnd, text: ` ${name}="${encoded}"` };
  }

  /** 删除属性（含前置空格，回到上一属性/标签名结尾）。 */
  remove(node: CsdNode, name: string): Replacement | null {
    const idx = node.attrs.findIndex((a) => a.name === name);
    if (idx === -1) return null;
    const attr = node.attrs[idx];
    const start = idx > 0 ? node.attrs[idx - 1].quoteEnd : node.openStart + 1 + node.name.length;
    return { start, end: attr.quoteEnd, text: '' };
  }
}
