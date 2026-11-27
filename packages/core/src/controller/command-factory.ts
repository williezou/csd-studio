/**
 * 控制层——工厂方法（Factory）：构造命令对象并注入其依赖。
 *
 * 命令需要 `AttributeManipulator`（View）与 `CsdSerializer`（View），
 * 工厂持有这些协作对象，在创建时装配——调用方无需关心装配细节。
 */

import type { Attr } from '../model/types.ts';
import type { AttributeManipulator } from '../view/attribute-manipulator.ts';
import type { CsdSerializer } from '../view/serializer.ts';
import { SetAttributeCommand } from '../command/set-attribute-command.ts';
import { RemoveAttributeCommand } from '../command/remove-attribute-command.ts';

export class CommandFactory {
  private readonly manipulator: AttributeManipulator;
  private readonly serializer: CsdSerializer;

  constructor(manipulator: AttributeManipulator, serializer: CsdSerializer) {
    this.manipulator = manipulator;
    this.serializer = serializer;
  }

  createSetAttribute(
    path: number[],
    name: string,
    value: string,
    oldRaw: string | null,
    label: string,
  ): SetAttributeCommand {
    return new SetAttributeCommand(path, name, value, oldRaw, label, this.manipulator, this.serializer);
  }

  createRemoveAttribute(
    path: number[],
    name: string,
    attr: Attr,
    originalIndex: number,
    label: string,
  ): RemoveAttributeCommand {
    return new RemoveAttributeCommand(
      path,
      name,
      attr.rawValue,
      attr.quote,
      originalIndex,
      label,
      this.manipulator,
      this.serializer,
    );
  }
}
