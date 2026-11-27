import { useCallback, useEffect, useState } from 'react';
import type { EditorState, LintIssue } from '../../../shared/ipc';

const EMPTY_STATE: EditorState = {
  filePath: null,
  dirty: false,
  canUndo: false,
  canRedo: false,
  nodeCount: 0,
  tree: null,
};

export interface WorkbenchController {
  state: EditorState;
  selectedPath: number[] | null;
  setSelectedPath: (path: number[]) => void;
  issues: LintIssue[];
  status: string;
  busy: boolean;
  open: () => Promise<void>;
  setAttr: (path: number[], name: string, value: string) => Promise<void>;
  removeAttr: (path: number[], name: string) => Promise<void>;
  undo: () => Promise<void>;
  redo: () => Promise<void>;
  save: () => Promise<void>;
  exportCsb: () => Promise<void>;
}

export function useWorkbench(): WorkbenchController {
  const [state, setState] = useState<EditorState>(EMPTY_STATE);
  const [selectedPath, setSelectedPath] = useState<number[] | null>(null);
  const [issues, setIssues] = useState<LintIssue[]>([]);
  const [status, setStatus] = useState('');
  const [busy, setBusy] = useState(false);

  useEffect(() => {
    let mounted = true;
    void window.workbench.getState().then((s) => { if (mounted) setState(s); });
    const unsub = window.workbench.onChanged((s) => { if (mounted) setState(s); });
    return () => {
      mounted = false;
      unsub();
    };
  }, []);

  const run = useCallback(async <T>(action: () => Promise<T>, onDone?: (value: T) => void): Promise<T | undefined> => {
    setBusy(true);
    setStatus('');
    try {
      const value = await action();
      onDone?.(value);
      return value;
    } catch (err) {
      setStatus(err instanceof Error ? err.message : String(err));
      return undefined;
    } finally {
      setBusy(false);
    }
  }, []);

  const open = useCallback(() => run(async () => {
    const result = await window.workbench.open();
    if (result) {
      setState(result.state);
      setSelectedPath(null);
      setIssues([]);
      setStatus(`已打开 ${result.state.filePath}`);
    }
  }), [run]);

  const setAttr = useCallback((path: number[], name: string, value: string) => run(async () => {
    setState(await window.workbench.setAttr({ path, name, value }));
  }), [run]);

  const removeAttr = useCallback((path: number[], name: string) => run(async () => {
    setState(await window.workbench.removeAttr({ path, name }));
  }), [run]);

  const undo = useCallback(() => run(async () => {
    setState(await window.workbench.undo());
  }), [run]);

  const redo = useCallback(() => run(async () => {
    setState(await window.workbench.redo());
  }), [run]);

  const save = useCallback(() => run(async () => {
    const result = await window.workbench.save();
    setState(result.state);
    setIssues(result.issues);
    setStatus(result.issues.length ? `已保存，${result.issues.length} 条规范告警` : '已保存');
  }), [run]);

  const exportCsb = useCallback(() => run(async () => {
    const result = await window.workbench.export();
    setIssues(result.issues);
    setStatus(`已编译 → ${result.outputPath}`);
  }), [run]);

  return {
    state,
    selectedPath,
    setSelectedPath,
    issues,
    status,
    busy,
    open,
    setAttr,
    removeAttr,
    undo,
    redo,
    save,
    exportCsb,
  };
}
