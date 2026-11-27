/**
 * @csdstudio/core 测试：parse → edit → write 字节稳定往返 + Undo/Redo。
 *
 * 覆盖：
 *  1. 解析真实结构 CSD，节点数 / 根名正确。
 *  2. 无编辑往返：文档源文本逐字节不变。
 *  3. 改属性值：仅目标值字节变化，其余字节（缩进/引号/实体/尾换行）原样。
 *  4. Undo：字节级还原（含实体二次编码回归）。
 *  5. 新增 / 删除属性及撤销还原位置。
 *  6. 实体编解码往返。
 */

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync, existsSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';

import {
  createCsdEditor,
  CsdParser,
  CsdDocument,
  CocosAttributeCodec,
} from '../src/index.ts';

const __dirname = dirname(fileURLToPath(import.meta.url));

/** 与真实 CSD 结构一致的迷你样例（2 空格缩进、` />` 自闭合、无尾换行）。 */
const FIXTURE = `<GameFile>
  <PropertyGroup Name="demo" Type="Node" ID="8c387929-3fb5-4605-8805-20d9918513e5" Version="3.10.0.0" />
  <Content ctype="GameProjectContent">
    <Content>
      <ObjectData Name="Node" Tag="1" ctype="GameNodeObjectData">
        <Size X="0.0000" Y="0.0000" />
        <Children>
          <AbstractNodeData Name="label" ActionTag="-118872834" Tag="2" IconVisible="False" FontSize="30" LabelText="Text Label&#xA;" HorizontalAlignmentType="HT_Center" ctype="TextObjectData">
            <Size X="800.0000" Y="140.0000" />
          </AbstractNodeData>
        </Children>
      </ObjectData>
    </Content>
  </Content>
</GameFile>`;

/** 深度优先找到第一个 Name 匹配的节点路径（测试辅助，避免硬编码过深路径）。 */
function pathByName(doc: CsdDocument, name: string): number[] | null {
  let found: number[] | null = null;
  doc.walk((n) => {
    if (found === null) {
      const attr = n.attrs.find((a) => a.name === 'Name');
      if (attr && attr.rawValue === name) found = n.path;
    }
  });
  return found;
}

test('解析：根名与节点数', () => {
  const editor = createCsdEditor(FIXTURE);
  const doc = editor.getDocument();
  assert.equal(doc.root?.name, 'GameFile');
  assert.ok(doc.nodeCount > 5, `节点数应 >5，实际 ${doc.nodeCount}`);
});

test('无编辑往返：源文本逐字节不变', () => {
  const parser = new CsdParser();
  const doc = parser.parse(FIXTURE);
  // 直接比较 parse 结果 source 与输入一致。
  assert.equal(doc.source, FIXTURE);
});

test('改属性值：仅目标值字节变化，其余原样', () => {
  const editor = createCsdEditor(FIXTURE);
  const label = pathByName(editor.getDocument(), 'label');
  assert.ok(label, '应找到 label 节点');
  editor.setAttr(label, 'FontSize', '36');
  const out = editor.getDocument().source;

  // 仅 FontSize="30" → FontSize="36"，其余字节应一致。
  assert.equal(out, FIXTURE.replace('FontSize="30"', 'FontSize="36"'));
});

test('改属性值（含换行）→ 编码为数值实体', () => {
  const editor = createCsdEditor(FIXTURE);
  const label = pathByName(editor.getDocument(), 'label');
  assert.ok(label);
  editor.setAttr(label, 'LabelText', '第一行\n第二行');
  assert.ok(editor.getDocument().source.includes('&#xA;'), '换行应编码为 &#xA;');
  // 解码读回应还原业务值。
  assert.equal(editor.getAttr(label, 'LabelText'), '第一行\n第二行');
});

test('Undo：改属性值字节级还原（含实体二次编码回归）', () => {
  const editor = createCsdEditor(FIXTURE);
  const label = pathByName(editor.getDocument(), 'label');
  assert.ok(label);

  // 原值 LabelText="Text Label&#xA;"（raw 为 `Text Label&#xA;`）。
  editor.setAttr(label, 'LabelText', '改后\n文本');
  assert.notEqual(editor.getDocument().source, FIXTURE);

  editor.undo();
  assert.equal(editor.getDocument().source, FIXTURE, 'undo 后应与原文逐字节一致');
  // 关键回归：raw 值 `Text Label&#xA;` 不能被二次编码成 `Text Label&amp;#xA;`。
  assert.ok(editor.getDocument().source.includes('LabelText="Text Label&#xA;"'));
  assert.ok(!editor.getDocument().source.includes('&amp;#xA;'));
});

test('Redo：重做恢复编辑结果', () => {
  const editor = createCsdEditor(FIXTURE);
  const label = pathByName(editor.getDocument(), 'label');
  assert.ok(label);
  editor.setAttr(label, 'FontSize', '36');
  const edited = editor.getDocument().source;
  editor.undo();
  assert.equal(editor.getDocument().source, FIXTURE);
  editor.redo();
  assert.equal(editor.getDocument().source, edited);
});

test('新增属性 → undo 删除', () => {
  const editor = createCsdEditor(FIXTURE);
  const label = pathByName(editor.getDocument(), 'label');
  assert.ok(label);

  editor.setAttr(label, 'TouchEnable', 'True');
  assert.ok(editor.getDocument().source.includes('TouchEnable="True"'));
  editor.undo();
  assert.equal(editor.getDocument().source, FIXTURE);
});

test('删除属性 → undo 还原到原位置', () => {
  const editor = createCsdEditor(FIXTURE);
  const label = pathByName(editor.getDocument(), 'label');
  assert.ok(label);

  editor.removeAttr(label, 'FontSize');
  assert.ok(!editor.getDocument().source.includes('FontSize="30"'), 'FontSize 应被删除');
  editor.undo();
  assert.equal(editor.getDocument().source, FIXTURE, 'undo 后应与原文逐字节一致');
});

test('删除首个属性 → undo 还原位置', () => {
  const editor = createCsdEditor(FIXTURE);
  const label = pathByName(editor.getDocument(), 'label');
  assert.ok(label);

  // label 的首个属性是 Name。
  editor.removeAttr(label, 'Name');
  assert.ok(!editor.getDocument().source.includes('Name="label"'));
  editor.undo();
  assert.equal(editor.getDocument().source, FIXTURE);
});

test('实体编解码往返', () => {
  const codec = new CocosAttributeCodec();
  const cases: Array<[string, string]> = [
    ['a & b', 'a &amp; b'],
    ['1 < 2', '1 &lt; 2'],
    ['x > y', 'x &gt; y'],
    ['say "hi"', 'say &quot;hi&quot;'],
    ['l1\nl2', 'l1&#xA;l2'],
  ];
  for (const [raw, encoded] of cases) {
    assert.equal(codec.encode(raw), encoded, `编码 ${JSON.stringify(raw)}`);
    assert.equal(codec.decode(encoded), raw, `解码 ${JSON.stringify(encoded)}`);
  }
});

test('真实 CSD 文件：parse → 改值 → undo 字节级还原', () => {
  // 真实语料（只读，零改动）：studioWorkspace/cocosstudio 下任一含实体的文件。
  const candidate = join(
    __dirname,
    '../../../../studioWorkspace/cocosstudio/eventA/eventHelper.csd',
  );
  if (!existsSync(candidate)) return; // 语料不在则跳过，保证测试自足。
  const source = readFileSync(candidate, 'utf8');

  const editor = createCsdEditor(source);
  const doc = editor.getDocument();
  assert.equal(doc.root?.name, 'GameFile');

  // 找第一个 LabelText 属性，改值再 undo。
  const found: Array<{ path: number[]; name: string }> = [];
  doc.walk((n) => {
    if (found.length === 0 && n.attrs.some((a) => a.name === 'LabelText')) {
      found.push({ path: n.path, name: 'LabelText' });
    }
  });
  if (found.length === 0) return;
  const target = found[0];

  editor.setAttr(target.path, target.name, '改后&#xA;');
  assert.notEqual(editor.getDocument().source, source);
  editor.undo();
  assert.equal(editor.getDocument().source, source, '真实文件 undo 后逐字节一致');
});
