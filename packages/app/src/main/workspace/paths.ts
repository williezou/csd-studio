/**
 * 工作区路径解析（依赖注入点，便于测试替换）。
 *
 * 目录约定（相对 csdstudio 仓库根 projectRoot）：
 *  - CSD 源目录：  <projectRoot>/../studioWorkspace/cocosstudio
 *  - CSB 输出目录：<projectRoot>/../studioWorkspace/res
 *  - engine 仓库：<projectRoot>/../engine
 *  - csd2csb 编译器：<projectRoot>/csd2csb/build/csd2csb
 *
 * 对 studioWorkspace / engine 的任何写入都必须经由本类解析出的路径，
 * 且仅在用户显式触发（保存 / 导出）时发生。
 */

import path from 'node:path';

export class WorkspacePaths {
  readonly projectRoot: string;
  readonly csdRoot: string;
  readonly csbRoot: string;
  readonly engineRoot: string;
  readonly csd2csbBinary: string;

  constructor(projectRoot: string) {
    this.projectRoot = projectRoot;
    this.csdRoot = path.resolve(projectRoot, '..', 'studioWorkspace', 'cocosstudio');
    this.csbRoot = path.resolve(projectRoot, '..', 'studioWorkspace', 'res');
    this.engineRoot = path.resolve(projectRoot, '..', 'engine');
    this.csd2csbBinary = path.join(projectRoot, 'csd2csb', 'build', 'csd2csb');
  }

  /** 将 CSD 绝对路径映射为镜像 CSB 输出路径：cocosstudio/<rel>.csd → res/<rel>.csb。 */
  toCsbPath(csdPath: string): string {
    const rel = path.relative(this.csdRoot, csdPath);
    if (rel.startsWith('..') || path.isAbsolute(rel)) {
      throw new Error(`CSD 路径不在源目录内：${csdPath}`);
    }
    const joined = path.join(this.csbRoot, rel);
    return joined.slice(0, -'.csd'.length) + '.csb';
  }
}
