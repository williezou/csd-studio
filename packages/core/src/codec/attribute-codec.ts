/**
 * 编解码层——策略模式（Strategy）：属性值的实体编解码。
 *
 * 严格对齐 Cocos Studio 的真实转义集合（经 N 个 CSD 实测）：
 *  - 出现过的实体：`&#xA;`（换行，数值形式）、`&gt;`、`&amp;`、`&quot;`。
 *  - 从未出现 `&lt;` / `&apos;`；单引号在双引号值内**不转义**（12 处实测）。
 *
 * 编码时只转义 `& < > "`，换行用 Cocos 的数值写法 `&#xA;`，单引号保持原样。
 *
 * 以接口 `AttributeEncoder` 抽象策略，`AttributeManipulator` / `CsdEditor`
 * 只依赖接口，从而可替换编码实现（未来若需兼容其它 Cocos 版本/方言）。
 */

export interface AttributeEncoder {
  /** 编码一个属性值，使其可安全放入双引号属性内，并与 Cocos 输出字节一致。 */
  encode(value: string): string;
  /** 解码属性值中的实体（含标准与数值形式）。未知实体保持原样。 */
  decode(raw: string): string;
}

/** Cocos Studio CSD 默认编解码策略。 */
export class CocosAttributeCodec implements AttributeEncoder {
  encode(value: string): string {
    let out = '';
    for (const ch of value) {
      switch (ch) {
        case '&':
          out += '&amp;';
          break;
        case '<':
          out += '&lt;';
          break;
        case '>':
          out += '&gt;';
          break;
        case '"':
          out += '&quot;';
          break;
        case '\n':
          out += '&#xA;';
          break;
        case '\r':
          out += '&#xD;';
          break;
        default:
          out += ch;
      }
    }
    return out;
  }

  decode(raw: string): string {
    return raw.replace(
      /&(#x[0-9a-fA-F]+|#[0-9]+|[a-zA-Z][a-zA-Z0-9]*);/g,
      (_m, body: string) => {
        if (body[0] === '#') {
          const hex = body[1] === 'x' || body[1] === 'X';
          const code = parseInt(body.slice(hex ? 2 : 1), hex ? 16 : 10);
          return Number.isFinite(code) ? String.fromCodePoint(code) : _m;
        }
        switch (body) {
          case 'amp':
            return '&';
          case 'lt':
            return '<';
          case 'gt':
            return '>';
          case 'quot':
            return '"';
          case 'apos':
            return "'";
          default:
            return _m;
        }
      },
    );
  }
}

/** 全局默认策略实例（单例，供未显式注入编码器的调用方使用）。 */
export const defaultAttributeCodec: AttributeEncoder = new CocosAttributeCodec();
