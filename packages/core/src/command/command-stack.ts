/**
 * 命令层——`CommandStack`：Undo/Redo 命令栈。
 *
 * 命令只存操作描述，状态随命令链重放——简单可靠，适合属性级高频编辑。
 * 栈自身不感知 manipulator/serializer，命令由工厂在构造时注入依赖，
 * 栈只需调用 `apply` / `unapply`。
 */

import type { CsdDocument } from '../model/document.ts';
import type { Command } from './command.ts';
import { merged } from './command.ts';

export class CommandStack {
  private undoStack: Command[] = [];
  private redoStack: Command[] = [];

  get canUndo(): boolean {
    return this.undoStack.length > 0;
  }

  get canRedo(): boolean {
    return this.redoStack.length > 0;
  }

  /** 应用一条命令到当前文档；清空 redo 栈。 */
  push(doc: CsdDocument, cmd: Command): CsdDocument {
    const last = this.undoStack[this.undoStack.length - 1];
    let next: CsdDocument;
    if (last && cmd.mergeableWith && cmd.mergeableWith(last)) {
      this.undoStack[this.undoStack.length - 1] = merged(last, cmd);
      next = cmd.apply(doc);
    } else {
      this.undoStack.push(cmd);
      next = cmd.apply(doc);
    }
    this.redoStack = [];
    return next;
  }

  undo(doc: CsdDocument): CsdDocument {
    const cmd = this.undoStack.pop();
    if (!cmd) return doc;
    const next = cmd.unapply(doc);
    this.redoStack.push(cmd);
    return next;
  }

  redo(doc: CsdDocument): CsdDocument {
    const cmd = this.redoStack.pop();
    if (!cmd) return doc;
    const next = cmd.apply(doc);
    this.undoStack.push(cmd);
    return next;
  }
}
