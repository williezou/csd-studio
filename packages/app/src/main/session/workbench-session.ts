/**
 * 会话层（Model 持有者）——`WorkbenchSession`：持有当前打开的 CSD 的编辑器实例，
 * 并维护"已保存快照"以计算脏状态。
 *
 * 它本身不参与字节改写，只编排 `@csdstudio/core` 的 `CsdEditor`。
 */

import { createCsdEditor } from '@csdstudio/core';
import type { CsdEditor } from '@csdstudio/core';

export class WorkbenchSession {
  private editor: CsdEditor | null = null;
  private _filePath: string | null = null;
  private savedSource: string | null = null;

  open(filePath: string, source: string): void {
    this.editor = createCsdEditor(source);
    this._filePath = filePath;
    this.savedSource = source;
  }

  close(): void {
    this.editor = null;
    this._filePath = null;
    this.savedSource = null;
  }

  get active(): CsdEditor | null {
    return this.editor;
  }

  get filePath(): string | null {
    return this._filePath;
  }

  get dirty(): boolean {
    return this.editor !== null
      && this.savedSource !== null
      && this.editor.getDocument().source !== this.savedSource;
  }

  get currentSource(): string | null {
    return this.editor?.getDocument().source ?? null;
  }

  markSaved(): void {
    this.savedSource = this.editor?.getDocument().source ?? null;
  }
}
