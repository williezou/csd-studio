interface StatusBarProps {
  status: string;
  busy: boolean;
  dirty: boolean;
  filePath: string | null;
  nodeCount: number;
}

export function StatusBar(props: StatusBarProps) {
  return (
    <div className="statusbar">
      <span className="status-file">{props.filePath ?? '未打开文件'}</span>
      <span className="status-spacer" />
      {props.dirty && <span className="status-dirty">已修改</span>}
      <span className="status-count">{props.nodeCount} 节点</span>
      {props.busy && <span className="status-busy">处理中…</span>}
      <span className="status-msg">{props.status}</span>
    </div>
  );
}
