/**
 * Electron 主进程入口 + 组合根（Composition Root）。
 *
 * 装配依赖：WorkspacePaths → CsdCompilerService → SnapshotMapper →
 * WorkbenchSession → IpcController，再交给 BrowserWindow。
 */

import { app, BrowserWindow } from 'electron';
import path from 'node:path';
import { defaultAttributeCodec } from '@csdstudio/core';
import { WorkspacePaths } from './workspace/paths';
import { CsdCompilerService } from './service/csd-compiler';
import { SnapshotMapper } from './view/snapshot-mapper';
import { WorkbenchSession } from './session/workbench-session';
import { IpcController } from './controller/ipc-controller';

function resolveProjectRoot(): string {
  const override = process.env.CSDSTUDIOSTUDIO_ROOT;
  if (override) return path.resolve(override);
  // __dirname = <root>/packages/app/out/main → 上溯 4 级到 csdstudio 仓库根。
  return path.resolve(__dirname, '..', '..', '..', '..');
}

let controller: IpcController | null = null;

function createWindow(): void {
  const win = new BrowserWindow({
    width: 1440,
    height: 900,
    minWidth: 960,
    minHeight: 640,
    title: 'csdstudio',
    webPreferences: {
      preload: path.join(__dirname, '../preload/index.js'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: false,
    },
  });

  if (!controller) {
    const paths = new WorkspacePaths(resolveProjectRoot());
    const compiler = new CsdCompilerService(paths.csd2csbBinary);
    const mapper = new SnapshotMapper((raw) => defaultAttributeCodec.decode(raw));
    const session = new WorkbenchSession();
    controller = new IpcController(session, mapper, compiler, paths);
  }
  controller.register(win);

  if (process.env.ELECTRON_RENDERER_URL) {
    void win.loadURL(process.env.ELECTRON_RENDERER_URL);
  } else {
    void win.loadFile(path.join(__dirname, '../renderer/index.html'));
  }
}

app.whenReady().then(() => {
  createWindow();
  app.on('activate', () => {
    if (BrowserWindow.getAllWindows().length === 0) createWindow();
  });
});

app.on('window-all-closed', () => {
  if (process.platform !== 'darwin') app.quit();
});
