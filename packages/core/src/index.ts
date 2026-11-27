/**
 * @csdstudio/core 公开入口（门面 + 组合根）。
 *
 * 按 MVC 分层导出：
 *  - Model：`CsdDocument` 及值类型（Attr / CsdNode / Replacement …）。
 *  - View：`CsdParser`（解析/构建）、`CsdSerializer`（字节写回）、
 *    `AttributeManipulator`（属性字节算术）。
 *  - Codec：`AttributeEncoder` 策略 + Cocos 实现。
 *  - Command：`Command` / `CommandStack` / 具体命令。
 *  - Controller：`CommandFactory`（工厂）、`CsdEditor`（门面）。
 *  - Observer：`ChangeObserver`。
 *
 * `createCsdEditor` 是组合根：装配依赖并返回可用的编辑器，调用方无需
 * 关心对象装配顺序。
 */

// Model
export { CsdDocument } from './model/document.ts';
export type {
  Attr,
  CsdNode,
  LineEnding,
  XmlDecl,
  LexicalMeta,
  Replacement,
} from './model/types.ts';

// Codec（策略）
export type { AttributeEncoder } from './codec/attribute-codec.ts';
export { CocosAttributeCodec, defaultAttributeCodec } from './codec/attribute-codec.ts';

// View
export { CsdParser } from './parser/csd-parser.ts';
export { CsdSerializer } from './view/serializer.ts';
export { AttributeManipulator } from './view/attribute-manipulator.ts';

// Command（命令）
export type { Command } from './command/command.ts';
export { CommandStack } from './command/command-stack.ts';
export { SetAttributeCommand } from './command/set-attribute-command.ts';
export { RemoveAttributeCommand } from './command/remove-attribute-command.ts';

// Controller
export { CommandFactory } from './controller/command-factory.ts';
export { CsdEditor } from './controller/csd-editor.ts';

// Observer
export { ChangeObserver } from './observer/change-observer.ts';
export type {
  DocumentChangedEvent,
  DocumentChangeListener,
} from './observer/change-observer.ts';

// 组合根
import { CsdParser } from './parser/csd-parser.ts';
import { CocosAttributeCodec } from './codec/attribute-codec.ts';
import { AttributeManipulator } from './view/attribute-manipulator.ts';
import { CsdSerializer } from './view/serializer.ts';
import { CommandFactory } from './controller/command-factory.ts';
import { CommandStack } from './command/command-stack.ts';
import { ChangeObserver } from './observer/change-observer.ts';
import { CsdEditor } from './controller/csd-editor.ts';

/** 装配默认依赖，创建 CSD 编辑器（可替换编码策略 / 解析器以满足扩展）。 */
export function createCsdEditor(source: string): CsdEditor {
  const parser = new CsdParser();
  const codec = new CocosAttributeCodec();
  const manipulator = new AttributeManipulator(codec);
  const serializer = new CsdSerializer(parser);
  const factory = new CommandFactory(manipulator, serializer);
  const stack = new CommandStack();
  const observer = new ChangeObserver();
  const document = parser.parse(source);
  return new CsdEditor(document, codec, stack, factory, observer);
}
