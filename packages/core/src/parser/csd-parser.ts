/**
 * 解析层（Builder）：把 CSD 源文本解析为带字节偏移的 `CsdDocument` 模型。
 *
 * 只服务于 CSD 子集（经 N 个真实文件实测）：
 *  - 无 DOCTYPE、无 CDATA、无注释、无处理指令（除首行 `<?xml?>`）。
 *  - 所有元素无文本内容，仅有标签间空白。
 *  - 属性值用双引号（仅 1 个文件声明用单引号，属性值无单引号实测）。
 *
 * 关键：解析器**不重建文本**，只记录偏移；重排/写回由 view 层 serializer 用
 * splice 完成。这里是 Builder（构造复杂模型对象），实现细节封装为模块私有函数。
 */

import type { Attr, CsdNode, LexicalMeta, XmlDecl, LineEnding } from '../model/types.ts';
import { CsdDocument } from '../model/document.ts';

const NAME_CHAR = /[A-Za-z0-9_:.\-]/;

function isNameChar(ch: string): boolean {
  return NAME_CHAR.test(ch);
}

interface ParsedElement {
  node: CsdNode;
  /** 该元素结束（含关闭标签 `>` 之后）的偏移。 */
  end: number;
}

/** CSD 解析器。每个实例无状态，`parse` 可安全复用。 */
export class CsdParser {
  /** 解析完整 CSD 文本，返回不可变 `CsdDocument`。抛错时携带 `pos` 便于定位。 */
  parse(source: string): CsdDocument {
    const meta = sniffMeta(source);

    let pos = 0;
    const len = source.length;

    // 跳过（可选）XML 声明。实测声明后跟换行。
    if (meta.hasXmlDecl && meta.xmlDecl) {
      pos = meta.xmlDecl.end;
    }

    const root = parseElement(source, pos, len, null, [], 0);
    if (!root) {
      return new CsdDocument(source, null, meta, 0);
    }

    let nodeCount = 0;
    walk(root.node, () => {
      nodeCount++;
    });

    return new CsdDocument(source, root.node, meta, nodeCount);
  }
}

function walk(node: CsdNode, fn: (n: CsdNode) => void): void {
  fn(node);
  for (const c of node.children) walk(c, fn);
}

function parseElement(
  source: string,
  start: number,
  len: number,
  parent: CsdNode | null,
  path: number[],
  depth: number,
): ParsedElement | null {
  // 找到下一个 `<`。
  const lt = source.indexOf('<', start);
  if (lt === -1) return null;

  // 若 `<` 后是 `/`，说明此处是关闭标签——由调用方处理，不应到达这里。
  if (source[lt + 1] === '/') return null;

  // 读取标签名。
  let i = lt + 1;
  const nameStart = i;
  while (i < len && isNameChar(source[i])) i++;
  const name = source.slice(nameStart, i);

  // 读取属性直到 `>` 或 `/>`。
  const attrs: Attr[] = [];
  for (;;) {
    i = skipWs(source, i, len);
    const c = source[i];
    if (c === undefined || c === '>') break;
    if (c === '/') {
      // 自闭合：`/>`。i 指向 `/`。
      i = expectSelfClose(source, i, len);
      break;
    }
    const attr = parseAttr(source, i, len);
    attrs.push(attr);
    i = attr.quoteEnd;
  }

  // 此时 i 指向 `>` 之后，或自闭合后。
  const selfClosing = source[i - 2] === '/' && source[i - 1] === '>';
  const openEnd = i;

  if (selfClosing) {
    const node: CsdNode = {
      name,
      attrs,
      children: [],
      selfClosing: true,
      openStart: lt,
      openEnd,
      closeStart: -1,
      closeEnd: -1,
      path,
      depth,
      parent,
    };
    return { node, end: openEnd };
  }

  // 非自闭合：先构造本节点（子元素稍后回填 parent），再递归解析子元素。
  const node: CsdNode = {
    name,
    attrs,
    children: [],
    selfClosing: false,
    openStart: lt,
    openEnd,
    closeStart: -1,
    closeEnd: -1,
    path,
    depth,
    parent,
  };

  const children: CsdNode[] = [];
  let childPos = openEnd;
  const childDepth = depth + 1;
  for (;;) {
    const nextLt = source.indexOf('<', childPos);
    if (nextLt === -1) {
      throw new Error(`parseCsd: 未闭合元素 <${name}> 于 offset ${lt}`);
    }
    if (source[nextLt + 1] === '/') {
      // 匹配关闭标签。
      const closeEnd = source.indexOf('>', nextLt);
      if (closeEnd === -1) {
        throw new Error(`parseCsd: 关闭标签未结束 <${name}> 于 offset ${nextLt}`);
      }
      node.closeStart = nextLt;
      node.closeEnd = closeEnd + 1;
      node.children = children;
      return { node, end: closeEnd + 1 };
    }
    // 子元素。
    const child = parseElement(
      source,
      nextLt,
      len,
      node,
      path.concat([children.length]),
      childDepth,
    );
    if (!child) {
      throw new Error(`parseCsd: 无法解析子元素于 offset ${nextLt}`);
    }
    children.push(child.node);
    childPos = child.end;
  }
}

function skipWs(source: string, i: number, len: number): number {
  while (i < len && /\s/.test(source[i])) i++;
  return i;
}

function expectSelfClose(source: string, i: number, len: number): number {
  // i 指向 `/`，期望 `/` 后是 `>`。
  if (source[i] === '/' && source[i + 1] === '>') return i + 2;
  // 兼容 `/>` 前有空格的情况（实测是 ` />`，空格在调用处已跳过）。
  let j = i;
  while (j < len && /\s/.test(source[j])) j++;
  if (source[j] === '/' && source[j + 1] === '>') return j + 2;
  throw new Error(`parseCsd: 非法自闭合标签于 offset ${i}`);
}

function parseAttr(source: string, i: number, len: number): Attr {
  // 读取属性名。
  const nameStart = i;
  while (i < len && isNameChar(source[i])) i++;
  const name = source.slice(nameStart, i);

  i = skipWs(source, i, len);
  if (source[i] !== '=') {
    throw new Error(`parseCsd: 属性 ${name} 缺少 '=' 于 offset ${i}`);
  }
  i = skipWs(source, i + 1, len);

  const quote = source[i];
  if (quote !== '"' && quote !== "'") {
    throw new Error(`parseCsd: 属性 ${name} 值缺少引号于 offset ${i}`);
  }
  const valueStart = i + 1;
  const valueEnd = source.indexOf(quote, valueStart);
  if (valueEnd === -1) {
    throw new Error(`parseCsd: 属性 ${name} 值引号未闭合于 offset ${i}`);
  }
  const quoteEnd = valueEnd + 1;

  return {
    name,
    rawValue: source.slice(valueStart, valueEnd),
    quoteStart: i,
    quoteEnd,
    valueStart,
    valueEnd,
    quote,
  };
}

function sniffMeta(source: string): LexicalMeta {
  const hasCrlf = source.includes('\r\n');
  const lineEnding: LineEnding = hasCrlf ? '\r\n' : '\n';

  const decl = parseXmlDecl(source);
  const trailingNewline = /[\r\n]$/.test(source);

  return {
    lineEnding,
    hasXmlDecl: decl !== null,
    xmlDecl: decl,
    trailingNewline,
    indentUnit: '  ',
  };
}

function parseXmlDecl(source: string): XmlDecl | null {
  const m = /^\s*<\?xml([^?]*)\?>/.exec(source);
  if (!m) return null;
  // 找出引号类型（version 属性）。
  const quote = /version\s*=\s*('|")/.exec(m[1]);
  return {
    start: m.index,
    end: m.index + m[0].length,
    quote: quote ? (quote[1] as '"' | "'") : '"',
  };
}
