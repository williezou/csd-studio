/**
 * 控制层（Controller）——`CsdEditor`：编排 Model / View / Command 的对象门面。
 *
 * 职责：
 *  - 持有当前文档（Model），暴露只读查询（getAttr / getAttrRaw / findNode / walk）。
 *  - 提供语义编辑操作（setAttr / removeAttr / undo / redo），
 *    每个操作委托 `CommandFactory` 构造命令，再交给 `CommandStack` 执行。
 *  - 每次文档变更后通过 `ChangeObserver` 发布事件（Observer 模式）。
 *
 * 设计模式总览：
 *  - Command（命令）+ Stack（撤销/重做）
 *  - Strategy（AttributeEncoder 注入）
 *  - Factory（CommandFactory 构造命令）
 *  - Observer（ChangeObserver 发布变更）
 *  - Facade（CsdEditor 对外统一入口）
 */

import type { CsdDocument } from '../model/document.ts';
import type { CsdNode } from '../model/types.ts';
import type { AttributeEncoder } from '../codec/attribute-codec.ts';
import { ChangeObserver } from '../observer/change-observer.ts';
import type { DocumentChangeListener } from '../observer/change-observer.ts';
import type { Command } from '../command/command.ts';
import type { CommandStack } from '../command/command-stack.ts';
import type { CommandFactory } from './command-factory.ts';

export class CsdEditor {
  private document: CsdDocument;
  private readonly codec: AttributeEncoder;
  private readonly stack: CommandStack;
  private readonly factory: CommandFactory;
  private readonly observer: ChangeObserver;

  constructor(
    document: CsdDocument,
    codec: AttributeEncoder,
    stack: CommandStack,
    factory: CommandFactory,
    observer: ChangeObserver,
  ) {
    this.document = document;
    this.codec = codec;
    this.stack = stack;
    this.factory = factory;
    this.observer = observer;
  }

  /** 当前文档（只读快照）。 */
  getDocument(): CsdDocument {
    return this.document;
  }

  get canUndo(): boolean {
    return this.stack.canUndo;
  }

  get canRedo(): boolean {
    return this.stack.canRedo;
  }

  /** 订阅文档变更事件；返回取消订阅函数。 */
  onChange(listener: DocumentChangeListener): () => void {
    return this.observer.subscribe(listener);
  }

  /** 按文档序索引路径定位节点。 */
  findNode(path: number[]): CsdNode | null {
    return this.document.findNode(path);
  }

  hasNode(path: number[]): boolean {
    return this.document.hasNode(path);
  }

  /** 深度优先遍历（文档序）。 */
  walk(fn: (node: CsdNode) => void): void {
    this.document.walk(fn);
  }

  /** 读取属性（解码后的业务值），不存在返回 undefined。 */
  getAttr(path: number[], name: string): string | undefined {
    const node = this.document.findNode(path);
    if (!node) return undefined;
    const attr = node.attrs.find((a) => a.name === name);
    if (!attr) return undefined;
    return this.codec.decode(attr.rawValue);
  }

  /** 读取属性原始文本（不解码）。 */
  getAttrRaw(path: number[], name: string): string | undefined {
    const node = this.document.findNode(path);
    return node?.attrs.find((a) => a.name === name)?.rawValue;
  }

  /** 修改（或新增）属性值；返回本实例以便链式调用。 */
  setAttr(path: number[], name: string, value: string): this {
    const node = this.document.findNode(path);
    if (!node) throw new Error(`setAttr: 找不到节点 ${JSON.stringify(path)}`);
    const existed = node.attrs.some((a) => a.name === name);
    const oldRaw = existed ? node.attrs.find((a) => a.name === name)!.rawValue : null;
    const label = existed ? `修改 ${node.name}.${name}` : `新增 ${node.name}.${name}`;
    this.commit(this.factory.createSetAttribute(path, name, value, oldRaw, label));
    return this;
  }

  /** 删除属性；返回本实例以便链式调用。 */
  removeAttr(path: number[], name: string): this {
    const node = this.document.findNode(path);
    if (!node) throw new Error(`removeAttr: 找不到节点 ${JSON.stringify(path)}`);
    const attr = node.attrs.find((a) => a.name === name);
    if (!attr) throw new Error(`removeAttr: 属性不存在 ${name}`);
    const originalIndex = node.attrs.indexOf(attr);
    const label = `删除 ${node.name}.${name}`;
    this.commit(this.factory.createRemoveAttribute(path, name, attr, originalIndex, label));
    return this;
  }

  undo(): this {
    this.document = this.stack.undo(this.document);
    this.notify();
    return this;
  }

  redo(): this {
    this.document = this.stack.redo(this.document);
    this.notify();
    return this;
  }

  private commit(command: Command): void {
    this.document = this.stack.push(this.document, command);
    this.notify();
  }

  private notify(): void {
    this.observer.notify({ document: this.document });
  }
}
