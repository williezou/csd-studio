import { useEffect, useState } from 'react';
import type { NodeSnapshot } from '../../../shared/ipc';

const pathKey = (path: number[]): string => path.join('.');

function nodeLabel(node: NodeSnapshot): string {
  const name = node.attrs.find((a) => a.name === 'Name')?.value;
  const tag = node.attrs.find((a) => a.name === 'Tag')?.value;
  if (name) return tag ? `${name} (${tag})` : name;
  if (tag) return `${node.name} (${tag})`;
  return node.name;
}

/** 场景根：全树唯一（通常唯一）的 ObjectData 节点。 */
function sceneRootPath(tree: NodeSnapshot | null): number[] | null {
  if (!tree) return null;
  const walk = (n: NodeSnapshot): number[] | null => {
    if (n.name === 'ObjectData') return n.path;
    for (const child of n.children) {
      const found = walk(child);
      if (found) return found;
    }
    return null;
  };
  return walk(tree);
}

function ancestorKeys(path: number[]): string[] {
  const keys: string[] = [];
  for (let i = 1; i <= path.length; i++) keys.push(path.slice(0, i).join('.'));
  return keys;
}

interface NodeTreeProps {
  tree: NodeSnapshot | null;
  selectedPath: number[] | null;
  onSelect: (path: number[]) => void;
}

export function NodeTree(props: NodeTreeProps) {
  const [expanded, setExpanded] = useState<Set<string>>(() => new Set(['']));

  useEffect(() => {
    const scene = sceneRootPath(props.tree);
    if (!scene) return;
    setExpanded((prev) => {
      const next = new Set(prev);
      for (const key of ancestorKeys(scene)) next.add(key);
      return next;
    });
  }, [props.tree]);

  useEffect(() => {
    const selected = props.selectedPath;
    if (!selected) return;
    setExpanded((prev) => {
      const next = new Set(prev);
      for (const key of ancestorKeys(selected)) next.add(key);
      return next;
    });
  }, [props.selectedPath]);

  if (!props.tree) {
    return <div className="tree-empty">打开一个 CSD 以查看节点树</div>;
  }

  const toggle = (key: string): void => {
    setExpanded((prev) => {
      const next = new Set(prev);
      if (next.has(key)) next.delete(key);
      else next.add(key);
      return next;
    });
  };

  const renderNode = (node: NodeSnapshot) => {
    const hasChildren = node.children.length > 0;
    const key = pathKey(node.path);
    const isExpanded = expanded.has(key);
    const isSelected = props.selectedPath !== null && pathKey(props.selectedPath) === key;
    return (
      <div key={key}>
        <div
          className={`tree-row${isSelected ? ' selected' : ''}`}
          style={{ paddingLeft: `${node.depth * 14 + 6}px` }}
          onClick={() => props.onSelect(node.path)}
        >
          <span
            className={`tree-toggle${hasChildren ? '' : ' leaf'}`}
            onClick={(event) => {
              if (!hasChildren) return;
              event.stopPropagation();
              toggle(key);
            }}
          >
            {hasChildren ? (isExpanded ? '▾' : '▸') : ''}
          </span>
          <span className="tree-label">{nodeLabel(node)}</span>
          <span className="tree-meta">{node.name}</span>
        </div>
        {hasChildren && isExpanded && <div>{node.children.map(renderNode)}</div>}
      </div>
    );
  };

  return <div className="tree">{renderNode(props.tree)}</div>;
}
