const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const { execFileSync } = require('node:child_process');
const os = require('node:os');

// CSD -> CSB regression harness. Point it at your own Cocos Studio workspace:
//   COCOS_ENGINE_ROOT  checkout containing src/bridge/BinaryLoader.js (CSB -> JSON decoder)
//   COCOS_STUDIO_ROOT  the `cocosstudio` directory holding the .csd files
//   COCOS_RES_ROOT     directory holding reference .csb files (or pass it as argv[2])
const ENGINE_ROOT = process.env.COCOS_ENGINE_ROOT
    ? path.resolve(process.env.COCOS_ENGINE_ROOT)
    : null;
const STUDIO_ROOT = process.env.COCOS_STUDIO_ROOT
    ? path.resolve(process.env.COCOS_STUDIO_ROOT)
    : null;
const REF_ROOT = process.argv[2]
    ? path.resolve(process.argv[2])
    : process.env.COCOS_RES_ROOT
      ? path.resolve(process.env.COCOS_RES_ROOT)
      : null;
if (!ENGINE_ROOT || !STUDIO_ROOT || !REF_ROOT) {
    console.error('Usage: COCOS_ENGINE_ROOT=<engine> COCOS_STUDIO_ROOT=<cocosstudio> '
        + 'COCOS_RES_ROOT=<res> node csd2csb/tests/batch_verify.cjs [refRoot]');
    process.exit(2);
}
const CSD2CSB_BIN = process.env.CSD2CSB_BIN
    ? path.resolve(process.env.CSD2CSB_BIN)
    : path.resolve(__dirname, '../build/csd2csb');

// Prepare BinaryLoader context
const context = vm.createContext({ cc: { sys: { isNative: true }, log() {} } });
vm.runInContext(
    fs.readFileSync(path.join(ENGINE_ROOT, 'src/bridge/BinaryLoader.js'), 'utf8'),
    context
);

// The decoder is whatever the engine's BinaryLoader.js exposes; probe a few
// conventional names so the harness is not tied to one runtime namespace.
const CSB2Json = typeof context.CSB2Json === 'function'
    ? context.CSB2Json
    : Object.values(context)
          .map((ns) => ns && ns.CSB2Json)
          .find((fn) => typeof fn === 'function');
if (!CSB2Json) {
    console.error('BinaryLoader.js did not expose a CSB2Json decoder.');
    process.exit(2);
}

function decodeCSB(filePath) {
    const bytes = new Uint8Array(fs.readFileSync(filePath));
    return JSON.parse(JSON.stringify(CSB2Json(bytes)));
}

function walkFiles(dir, ext, out = []) {
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
        const full = path.join(dir, entry.name);
        if (entry.isDirectory()) {
            walkFiles(full, ext, out);
        } else if (entry.name.endsWith(ext)) {
            out.push(full);
        }
    }
    return out;
}

function diffObjects(a, b, curPath = '', diffs = []) {
    if (diffs.length >= 10) return diffs;
    if (a === b) return diffs;
    if (typeof a === 'number' && typeof b === 'number' && Math.abs(a - b) < 1e-5) {
        return diffs;
    }
    if (typeof a !== typeof b || a === null || b === null || typeof a !== 'object') {
        diffs.push({ path: curPath, expected: a, actual: b });
        return diffs;
    }
    if (Array.isArray(a) !== Array.isArray(b)) {
        diffs.push({ path: curPath, expected: a, actual: b });
        return diffs;
    }
    if (Array.isArray(a)) {
        if (a.length !== b.length) {
            diffs.push({ path: curPath + '.length', expected: a.length, actual: b.length });
            return diffs;
        }
        for (let i = 0; i < a.length; i++) {
            diffObjects(a[i], b[i], `${curPath}[${i}]`, diffs);
            if (diffs.length >= 10) return diffs;
        }
        return diffs;
    }
    const keys = new Set([...Object.keys(a), ...Object.keys(b)]);
    for (const k of keys) {
        diffObjects(a[k], b[k], curPath ? `${curPath}.${k}` : k, diffs);
        if (diffs.length >= 10) return diffs;
    }
    return diffs;
}

const csdFiles = walkFiles(STUDIO_ROOT, '.csd').sort();
const tmpDir = fs.mkdtempSync(path.join(os.tmpdir(), 'csd2csb-batch-'));

let totalCsd = csdFiles.length;
let compileOk = 0;
let compileFail = [];
let matchedPairCount = 0;
let exactMatchCount = 0;
let diffFiles = [];

for (let i = 0; i < csdFiles.length; i++) {
    const csdPath = csdFiles[i];
    const rel = path.relative(STUDIO_ROOT, csdPath);
    const outCsb = path.join(tmpDir, rel.replace(/\.csd$/, '.csb'));
    fs.mkdirSync(path.dirname(outCsb), { recursive: true });

    try {
        execFileSync(CSD2CSB_BIN, [csdPath, outCsb], { stdio: 'pipe' });
        compileOk++;
    } catch (e) {
        compileFail.push({ rel, error: e.stderr ? e.stderr.toString() : e.message });
        continue;
    }

    // Check if there is a same-relative-path .csb under the reference root
    const refCsb = path.join(REF_ROOT, rel.replace(/\.csd$/, '.csb'));
    if (fs.existsSync(refCsb)) {
        matchedPairCount++;
        try {
            const expected = decodeCSB(refCsb);
            const actual = decodeCSB(outCsb);
            const diffs = diffObjects(expected, actual);
            if (diffs.length === 0) {
                exactMatchCount++;
            } else {
                diffFiles.push({ rel, diffs });
            }
        } catch (err) {
            diffFiles.push({ rel, decodeError: err.message });
        }
    }
}

fs.rmSync(tmpDir, { recursive: true, force: true });

console.log('=== csd2csb 全量批量测试报告 ===');
console.log(`总 CSD 文件数:        ${totalCsd}`);
console.log(`编译 & FB 校验通过:   ${compileOk} / ${totalCsd}`);
console.log(`编译失败数:           ${compileFail.length}`);
console.log(`参考产物同路径对:   ${matchedPairCount}`);
console.log(`100% 属性完全一致:    ${exactMatchCount} / ${matchedPairCount}`);
console.log(`存在属性差异文件数:   ${diffFiles.length}`);

if (compileFail.length > 0) {
    console.log('\n--- 编译失败列表 ---');
    for (const f of compileFail.slice(0, 10)) {
        console.log(f.rel, f.error);
    }
}

if (diffFiles.length > 0) {
    console.log('\n--- 属性差异样本 (前 15 个) ---');
    for (const f of diffFiles) {
        console.log(`\n[${f.rel}]`);
        if (f.decodeError) {
            console.log('  Decode Error:', f.decodeError);
        } else {
            for (const d of f.diffs.slice(0, 4)) {
                console.log(`  ${d.path}: expected=${JSON.stringify(d.expected)} actual=${JSON.stringify(d.actual)}`);
            }
        }
    }
}
