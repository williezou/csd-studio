import { useEffect } from 'react';
import { useWorkbench } from './hooks/useWorkbench';
import { Toolbar } from './components/Toolbar';
import { NodeTree } from './components/NodeTree';
import { PropertyPanel } from './components/PropertyPanel';
import { StatusBar } from './components/StatusBar';
import { IssuePanel } from './components/IssuePanel';

export function App() {
  const {
    state, selectedPath, setSelectedPath, issues, status, busy,
    open, setAttr, removeAttr, undo, redo, save, exportCsb,
  } = useWorkbench();

  useEffect(() => {
    const onKey = (event: KeyboardEvent): void => {
      if (!(event.metaKey || event.ctrlKey)) return;
      const key = event.key.toLowerCase();
      if (key === 's') {
        event.preventDefault();
        void save();
      } else if (key === 'e') {
        event.preventDefault();
        void exportCsb();
      } else if (key === 'o') {
        event.preventDefault();
        void open();
      } else if (key === 'z' && event.shiftKey) {
        event.preventDefault();
        void redo();
      } else if (key === 'z') {
        event.preventDefault();
        void undo();
      }
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, [save, exportCsb, open, redo, undo]);

  return (
    <div className="app">
      <Toolbar
        filePath={state.filePath}
        dirty={state.dirty}
        canUndo={state.canUndo}
        canRedo={state.canRedo}
        busy={busy}
        onOpen={open}
        onSave={save}
        onExport={exportCsb}
        onUndo={undo}
        onRedo={redo}
      />
      <div className="body">
        <aside className="sidebar">
          <NodeTree tree={state.tree} selectedPath={selectedPath} onSelect={setSelectedPath} />
        </aside>
        <main className="content">
          <PropertyPanel
            tree={state.tree}
            selectedPath={selectedPath}
            onChange={setAttr}
            onRemove={removeAttr}
          />
        </main>
      </div>
      <IssuePanel issues={issues} />
      <StatusBar
        status={status}
        busy={busy}
        dirty={state.dirty}
        filePath={state.filePath}
        nodeCount={state.nodeCount}
      />
    </div>
  );
}
