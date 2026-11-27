/**
 * 控制层（Controller）——`IpcController`：把渲染进程的 IPC 请求编排到会话、
 * 快照映射与编译器服务，并把状态变更广播回渲染进程。
 */

import { ipcMain, dialog, BrowserWindow } from 'electron';
import { readFile, writeFile, mkdir } from 'node:fs/promises';
import path from 'node:path';
import type { CsdEditor } from '@csdstudio/core';
import { IPC } from '../../shared/ipc';
import type {
  EditorState,
  OpenResult,
  SaveResult,
  ExportResult,
  SetAttrPayload,
  RemoveAttrPayload,
} from '../../shared/ipc';
import type { WorkbenchSession } from '../session/workbench-session';
import type { SnapshotMapper } from '../view/snapshot-mapper';
import type { CsdCompilerService } from '../service/csd-compiler';
import type { WorkspacePaths } from '../workspace/paths';

export class IpcController {
  private readonly session: WorkbenchSession;
  private readonly mapper: SnapshotMapper;
  private readonly compiler: CsdCompilerService;
  private readonly paths: WorkspacePaths;
  private win: BrowserWindow | null = null;
  private registered = false;

  constructor(
    session: WorkbenchSession,
    mapper: SnapshotMapper,
    compiler: CsdCompilerService,
    paths: WorkspacePaths,
  ) {
    this.session = session;
    this.mapper = mapper;
    this.compiler = compiler;
    this.paths = paths;
  }

  register(win: BrowserWindow): void {
    this.win = win;
    win.on('closed', () => {
      if (this.win === win) this.win = null;
    });
    if (this.registered) return;
    this.registered = true;

    ipcMain.handle(IPC.open, () => this.handleOpen());
    ipcMain.handle(IPC.getState, () => this.state());
    ipcMain.handle(IPC.setAttr, (_event, payload: SetAttrPayload) =>
      this.mutate((editor) => editor.setAttr(payload.path, payload.name, payload.value)));
    ipcMain.handle(IPC.removeAttr, (_event, payload: RemoveAttrPayload) =>
      this.mutate((editor) => editor.removeAttr(payload.path, payload.name)));
    ipcMain.handle(IPC.undo, () => this.mutate((editor) => editor.undo()));
    ipcMain.handle(IPC.redo, () => this.mutate((editor) => editor.redo()));
    ipcMain.handle(IPC.save, () => this.handleSave());
    ipcMain.handle(IPC.export, () => this.handleExport());
  }

  private async handleOpen(): Promise<OpenResult | null> {
    const result = await dialog.showOpenDialog({
      title: '打开 CSD',
      defaultPath: this.paths.csdRoot,
      properties: ['openFile'],
      filters: [{ name: 'Cocos Studio 工程', extensions: ['csd'] }],
    });
    const file = result.filePaths[0];
    if (!file) return null;
    const source = await readFile(file, 'utf8');
    this.session.open(file, source);
    return { state: this.state(), source };
  }

  private async handleSave(): Promise<SaveResult> {
    const filePath = this.requirePath();
    const source = this.requireSource();
    await writeFile(filePath, source, 'utf8');
    this.session.markSaved();
    const issues = await this.compiler.check(filePath);
    this.broadcast();
    return { state: this.state(), issues };
  }

  private async handleExport(): Promise<ExportResult> {
    const filePath = this.requirePath();
    // 先落盘当前内存源，保证"所见即所编译"（未保存修改也会被编译）。
    await writeFile(filePath, this.requireSource(), 'utf8');
    this.session.markSaved();
    try {
      const outputPath = this.paths.toCsbPath(filePath);
      await mkdir(path.dirname(outputPath), { recursive: true });
      const issues = await this.compiler.compile(filePath, outputPath);
      return { state: this.state(), outputPath, issues };
    } finally {
      this.broadcast();
    }
  }

  private mutate(fn: (editor: CsdEditor) => unknown): EditorState {
    const editor = this.requireEditor();
    fn(editor);
    this.broadcast();
    return this.state();
  }

  private state(): EditorState {
    const editor = this.session.active;
    if (!editor) {
      return { filePath: null, dirty: false, canUndo: false, canRedo: false, nodeCount: 0, tree: null };
    }
    const document = editor.getDocument();
    return this.mapper.buildState({
      filePath: this.session.filePath,
      dirty: this.session.dirty,
      canUndo: editor.canUndo,
      canRedo: editor.canRedo,
      root: document.root,
      nodeCount: document.nodeCount,
    });
  }

  private requireEditor(): CsdEditor {
    const editor = this.session.active;
    if (!editor) throw new Error('尚未打开任何 CSD');
    return editor;
  }

  private requirePath(): string {
    const filePath = this.session.filePath;
    if (!filePath) throw new Error('尚未打开任何 CSD');
    return filePath;
  }

  private requireSource(): string {
    const source = this.session.currentSource;
    if (source === null) throw new Error('尚未打开任何 CSD');
    return source;
  }

  private broadcast(): void {
    this.win?.webContents.send(IPC.changed, this.state());
  }
}
