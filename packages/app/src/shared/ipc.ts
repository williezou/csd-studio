/**
 * 主进程 ↔ 渲染进程的 IPC 契约（shared）：频道名 + 载荷类型。
 *
 * 仅含纯类型与字符串常量，可被 main / preload / renderer 三方安全共享，
 * 不引入任何 Node 或 DOM 依赖。
 */

export const IPC = {
  open: 'workbench:open',
  getState: 'workbench:getState',
  setAttr: 'workbench:setAttr',
  removeAttr: 'workbench:removeAttr',
  undo: 'workbench:undo',
  redo: 'workbench:redo',
  save: 'workbench:save',
  export: 'workbench:export',
  changed: 'workbench:changed',
} as const;

/** 单个属性的快照：解码后的业务值与原始字节并存。 */
export interface AttrSnapshot {
  name: string;
  /** 解码后的业务值（用于属性面板展示与编辑）。 */
  value: string;
  /** 原始字节（供参考，不参与编辑，避免实体二次编码）。 */
  raw: string;
}

/** 文档树节点快照（JSON 安全，可跨 IPC 传输）。 */
export interface NodeSnapshot {
  path: number[];
  name: string;
  depth: number;
  attrs: AttrSnapshot[];
  children: NodeSnapshot[];
}

/** 编辑器整体状态（不含全量源文本，控制 IPC 载荷）。 */
export interface EditorState {
  filePath: string | null;
  dirty: boolean;
  canUndo: boolean;
  canRedo: boolean;
  nodeCount: number;
  tree: NodeSnapshot | null;
}

/** csd2csb --check 解析出的一条规范告警。 */
export interface LintIssue {
  rule: string;
  nodeName: string;
  ctype: string;
  message: string;
}

export interface OpenResult {
  state: EditorState;
  source: string;
}

export interface SaveResult {
  state: EditorState;
  issues: LintIssue[];
}

export interface ExportResult {
  state: EditorState;
  outputPath: string;
  issues: LintIssue[];
}

export interface SetAttrPayload {
  path: number[];
  name: string;
  value: string;
}

export interface RemoveAttrPayload {
  path: number[];
  name: string;
}

/** preload 通过 contextBridge 暴露到渲染进程的 API 形状。 */
export interface WorkbenchApi {
  open(): Promise<OpenResult | null>;
  getState(): Promise<EditorState>;
  setAttr(payload: SetAttrPayload): Promise<EditorState>;
  removeAttr(payload: RemoveAttrPayload): Promise<EditorState>;
  undo(): Promise<EditorState>;
  redo(): Promise<EditorState>;
  save(): Promise<SaveResult>;
  export(): Promise<ExportResult>;
  onChanged(cb: (state: EditorState) => void): () => void;
}
