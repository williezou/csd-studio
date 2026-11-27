/**
 * 命令层——`SetAttributeCommand`：修改（或新增）节点属性值的命令。
 *
 * 关键正确性约束：
 *  - apply：属性存在则按业务值编码改写；不存在则追加。
 *  - unapply：曾存在 → 用**原始字节**直接写回（`setRaw`，绝不再编码，避免
 *    `Hello&#xA;World` 被二次编码成 `Hello&amp;#xA;World`）；曾不存在 → 删除。
 */

import type { CsdDocument } from '../model/document.ts';
import type { Command } from './command.ts';
import type { AttributeManipulator } from '../view/attribute-manipulator.ts';
import type { CsdSerializer } from '../view/serializer.ts';

export class SetAttributeCommand implements Command {
  readonly label: string;

  private readonly path: number[];
  private readonly name: string;
  /** 目标业务值（apply 时编码后写入）。 */
  private readonly value: string;
  /** 修改前的原始字节（属性原本不存在则为 null）。 */
  private readonly oldRaw: string | null;
  private readonly manipulator: AttributeManipulator;
  private readonly serializer: CsdSerializer;

  constructor(
    path: number[],
    name: string,
    value: string,
    oldRaw: string | null,
    label: string,
    manipulator: AttributeManipulator,
    serializer: CsdSerializer,
  ) {
    this.path = path;
    this.name = name;
    this.value = value;
    this.oldRaw = oldRaw;
    this.label = label;
    this.manipulator = manipulator;
    this.serializer = serializer;
  }

  apply(doc: CsdDocument): CsdDocument {
    const node = doc.findNode(this.path);
    if (!node) return doc;
    const attr = node.attrs.find((a) => a.name === this.name);
    const rep = attr
      ? this.manipulator.setValue(attr, this.value)
      : this.manipulator.append(node, this.name, this.value);
    return this.serializer.apply(doc, [rep]);
  }

  unapply(doc: CsdDocument): CsdDocument {
    const node = doc.findNode(this.path);
    if (!node) return doc;
    if (this.oldRaw === null) {
      const rep = this.manipulator.remove(node, this.name);
      return rep ? this.serializer.apply(doc, [rep]) : doc;
    }
    const attr = node.attrs.find((a) => a.name === this.name);
    if (!attr) return doc;
    // 直接写回原始字节，避免二次编码。
    return this.serializer.apply(doc, [this.manipulator.setRaw(attr, this.oldRaw)]);
  }
}
