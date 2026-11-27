/**
 * 模型层（Model）——值类型：字节级精确位置 + 词法元数据。
 *
 * 这些是纯数据（value object），不带行为，由 parser 构造、document 聚合。
 * 面向对象的分工：状态在这里，行为（查询 / 编辑 / 序列化）分散到 document /
 * editor / view 的类中，符合"数据与操作分离 + 依赖倒置"的习惯。
 */

/** 单个 XML 属性的字节级精确位置。 */
export interface Attr {
  name: string;
  /** 引号之间的原始文本，**不**做实体解码（如 `&#xA;` 原样保留）。 */
  rawValue: string;
  /** 左引号字符的偏移。 */
  quoteStart: number;
  /** 右引号字符之后（不含）的偏移。 */
  quoteEnd: number;
  /** 内容首字符偏移（左引号之后）。 */
  valueStart: number;
  /** 内容末字符之后（右引号之前）的偏移。 */
  valueEnd: number;
  /** 使用的引号字符（决定值内转义规则）。 */
  quote: '"' | "'";
}

/** 树中的一个元素节点。 */
export interface CsdNode {
  /** 标签名，如 `AbstractNodeData` / `Size` / `Children`。 */
  name: string;
  /** 有序属性列表（保持源文件顺序）。 */
  attrs: Attr[];
  children: CsdNode[];
  selfClosing: boolean;
  /** 打开标签 `<` 的偏移。 */
  openStart: number;
  /** 打开标签结尾（`>` 或 `/>` 之后）的偏移。 */
  openEnd: number;
  /** 关闭标签 `<` 的偏移（仅非自闭合元素，否则 -1）。 */
  closeStart: number;
  /** 关闭标签 `>` 之后的偏移（仅非自闭合元素，否则 -1）。 */
  closeEnd: number;
  /** 文档序索引路径，根为 `[]`，`[0,2]` 表示根第 1 子元素的第 3 子元素。 */
  path: number[];
  depth: number;
  parent: CsdNode | null;
}

export type LineEnding = '\n' | '\r\n';

export interface XmlDecl {
  start: number;
  end: number;
  quote: '"' | "'";
}

export interface LexicalMeta {
  lineEnding: LineEnding;
  /** 是否含 `<?xml ...?>` 声明（全库仅 1 个文件，且用单引号）。 */
  hasXmlDecl: boolean;
  xmlDecl: XmlDecl | null;
  /** 文件是否以换行符结尾（默认无尾换行，需原样保留）。 */
  trailingNewline: boolean;
  /** 缩进单位（实测全库 2 空格）。 */
  indentUnit: string;
}

/** 一次文本替换。 */
export interface Replacement {
  start: number;
  end: number;
  text: string;
}
