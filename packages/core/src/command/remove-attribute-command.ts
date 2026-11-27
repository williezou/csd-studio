/**
 * 命令层——`RemoveAttributeCommand`：删除节点属性的命令。
 *
 * unapply 把属性还原到**原位置**（按删除前记录的属性索引定位插入点），
 * 值用原始字节写回，避免实体二次编码。
 */

import type { CsdDocument } from '../model/document.ts';
import type { Command } from './command.ts';
import type { AttributeManipulator } from '../view/attribute-manipulator.ts';
import type { CsdSerializer } from '../view/serializer.ts';

export class RemoveAttributeCommand implements Command {
  readonly label: string;

  private readonly path: number[];
  private readonly name: string;
  private readonly raw: string;
  private readonly quote: '"' | "'";
  private readonly originalIndex: number;
  private readonly manipulator: AttributeManipulator;
  private readonly serializer: CsdSerializer;

  constructor(
    path: number[],
    name: string,
    raw: string,
    quote: '"' | "'",
    originalIndex: number,
    label: string,
    manipulator: AttributeManipulator,
    serializer: CsdSerializer,
  ) {
    this.path = path;
    this.name = name;
    this.raw = raw;
    this.quote = quote;
    this.originalIndex = originalIndex;
    this.label = label;
    this.manipulator = manipulator;
    this.serializer = serializer;
  }

  apply(doc: CsdDocument): CsdDocument {
    const node = doc.findNode(this.path);
    if (!node) return doc;
    const rep = this.manipulator.remove(node, this.name);
    return rep ? this.serializer.apply(doc, [rep]) : doc;
  }

  unapply(doc: CsdDocument): CsdDocument {
    const node = doc.findNode(this.path);
    if (!node) return doc;
    const text = ` ${this.name}=${this.quote}${this.raw}${this.quote}`;
    // 还原到原位置：与 `remove` 的删除起点一致——前一个属性的引号之后
    // （若为首个属性则为标签名之后）。删除后原索引之前的属性未移位，
    // 故其 quoteEnd 仍是当初的删除起点。
    const insertAt =
      this.originalIndex > 0
        ? node.attrs[this.originalIndex - 1].quoteEnd
        : node.openStart + 1 + node.name.length;
    return this.serializer.apply(doc, [{ start: insertAt, end: insertAt, text }]);
  }
}
