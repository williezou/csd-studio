interface ToolbarProps {
  filePath: string | null;
  dirty: boolean;
  canUndo: boolean;
  canRedo: boolean;
  busy: boolean;
  onOpen: () => void;
  onSave: () => void;
  onExport: () => void;
  onUndo: () => void;
  onRedo: () => void;
}

export function Toolbar(props: ToolbarProps) {
  const hasFile = props.filePath !== null;
  return (
    <div className="toolbar">
      <button onClick={props.onOpen} disabled={props.busy}>打开 ⌘O</button>
      <button onClick={props.onSave} disabled={props.busy || !hasFile}>保存 ⌘S</button>
      <button onClick={props.onExport} disabled={props.busy || !hasFile}>编译 ⌘E</button>
      <span className="toolbar-sep" />
      <button onClick={props.onUndo} disabled={!props.canUndo || props.busy}>撤销 ⌘Z</button>
      <button onClick={props.onRedo} disabled={!props.canRedo || props.busy}>重做 ⇧⌘Z</button>
      <span className="toolbar-spacer" />
      {props.dirty && <span className="dirty-dot" title="有未保存修改">● 未保存</span>}
    </div>
  );
}
