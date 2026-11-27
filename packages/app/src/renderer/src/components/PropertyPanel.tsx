import { useEffect, useState } from 'react';
import type { AttrSnapshot, NodeSnapshot } from '../../../shared/ipc';

function findNode(tree: NodeSnapshot | null, path: number[] | null): NodeSnapshot | null {
  if (!tree || !path) return null;
  if (path.length === 0) return tree;
  let current = tree;
  for (const idx of path) {
    if (idx < 0 || idx >= current.children.length) return null;
    current = current.children[idx];
  }
  return current;
}

interface PropertyPanelProps {
  tree: NodeSnapshot | null;
  selectedPath: number[] | null;
  onChange: (path: number[], name: string, value: string) => void;
  onRemove: (path: number[], name: string) => void;
}

export function PropertyPanel(props: PropertyPanelProps) {
  const node = findNode(props.tree, props.selectedPath);

  if (!node) {
    return <div className="panel-empty">在左侧选择节点以编辑属性</div>;
  }

  return (
    <div className="property-panel">
      <div className="panel-header">
        <span className="panel-title">{node.name}</span>
        <span className="panel-sub">{node.path.length === 0 ? '根节点' : node.path.join(' → ')}</span>
      </div>
      <div className="attr-list">
        {node.attrs.map((attr) => (
          <AttrRow
            key={`${node.path.join('.')}:${attr.name}`}
            attr={attr}
            nodePath={node.path}
            onChange={props.onChange}
            onRemove={props.onRemove}
          />
        ))}
        {node.attrs.length === 0 && <div className="attr-empty">无属性</div>}
      </div>
    </div>
  );
}

interface AttrRowProps {
  attr: AttrSnapshot;
  nodePath: number[];
  onChange: (path: number[], name: string, value: string) => void;
  onRemove: (path: number[], name: string) => void;
}

function AttrRow(props: AttrRowProps) {
  const [value, setValue] = useState(props.attr.value);
  const [editing, setEditing] = useState(false);

  useEffect(() => {
    setValue(props.attr.value);
  }, [props.attr.value]);

  const commit = (): void => {
    if (value !== props.attr.value) props.onChange(props.nodePath, props.attr.name, value);
    setEditing(false);
  };

  return (
    <div className="attr-row">
      <span className="attr-name" title={props.attr.name}>{props.attr.name}</span>
      {editing ? (
        <input
          className="attr-input"
          value={value}
          autoFocus
          onChange={(event) => setValue(event.target.value)}
          onBlur={commit}
          onKeyDown={(event) => {
            if (event.key === 'Enter') commit();
            else if (event.key === 'Escape') {
              setValue(props.attr.value);
              setEditing(false);
            }
          }}
        />
      ) : (
        <span className="attr-value" onDoubleClick={() => setEditing(true)}>{props.attr.value}</span>
      )}
      <button
        className="attr-remove"
        title="删除属性"
        onClick={() => props.onRemove(props.nodePath, props.attr.name)}
      >
        ×
      </button>
    </div>
  );
}
