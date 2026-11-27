/**
 * 视图层（View）——`CsdSerializer`：把编辑产生的字节替换写回，产出新文档。
 *
 * 编辑操作（改属性值、增删节点、改属性集）只产出 `Replacement[]`，
 * `apply` 将替换按位置从后往前应用，其余字节原样保留，从而天然保持
 * 缩进 / 引号风格 / 实体形式 / CRLF / 尾换行等词法细节。
 *
 * 在 MVC 语义里，"渲染出最终文本" 即视图职责；这里视图是字节级的，而非 DOM。
 */

import type { CsdDocument } from '../model/document.ts';
import type { Replacement } from '../model/types.ts';
import type { CsdParser } from '../parser/csd-parser.ts';

export class CsdSerializer {
  private readonly parser: CsdParser;

  constructor(parser: CsdParser) {
    this.parser = parser;
  }

  /** 应用替换并返回新文档（保留原始词法元数据）。 */
  apply(document: CsdDocument, replacements: Replacement[]): CsdDocument {
    if (replacements.length === 0) return document;

    // 从后往前应用，避免偏移漂移。
    const sorted = [...replacements].sort((a, b) => a.start - b.start);
    let out = document.source;
    for (let k = sorted.length - 1; k >= 0; k--) {
      const r = sorted[k];
      out = out.slice(0, r.start) + r.text + out.slice(r.end);
    }

    return this.parser.parse(out);
  }
}
