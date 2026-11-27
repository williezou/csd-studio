/**
 * 预加载脚本：通过 contextBridge 暴露类型化的 WorkbenchApi 到渲染进程。
 * 渲染进程只接触这份白名单 API，不接触 Node 能力。
 */

import { contextBridge, ipcRenderer } from 'electron';
import type { IpcRendererEvent } from 'electron';
import { IPC } from '../shared/ipc';
import type {
  EditorState,
  ExportResult,
  OpenResult,
  RemoveAttrPayload,
  SaveResult,
  SetAttrPayload,
  WorkbenchApi,
} from '../shared/ipc';

const api: WorkbenchApi = {
  open: () => ipcRenderer.invoke(IPC.open) as Promise<OpenResult | null>,
  getState: () => ipcRenderer.invoke(IPC.getState) as Promise<EditorState>,
  setAttr: (payload: SetAttrPayload) =>
    ipcRenderer.invoke(IPC.setAttr, payload) as Promise<EditorState>,
  removeAttr: (payload: RemoveAttrPayload) =>
    ipcRenderer.invoke(IPC.removeAttr, payload) as Promise<EditorState>,
  undo: () => ipcRenderer.invoke(IPC.undo) as Promise<EditorState>,
  redo: () => ipcRenderer.invoke(IPC.redo) as Promise<EditorState>,
  save: () => ipcRenderer.invoke(IPC.save) as Promise<SaveResult>,
  export: () => ipcRenderer.invoke(IPC.export) as Promise<ExportResult>,
  onChanged: (cb: (state: EditorState) => void) => {
    const listener = (_event: IpcRendererEvent, state: EditorState): void => cb(state);
    ipcRenderer.on(IPC.changed, listener);
    return () => ipcRenderer.removeListener(IPC.changed, listener);
  },
};

contextBridge.exposeInMainWorld('workbench', api);
