/**
 * 服务层（Service）——`CsdCompilerService`：封装 csd2csb 二进制（Adapter 模式）。
 *
 * 主进程通过子进程调用原生编译器，把退出码与 stderr 规约为类型化结果：
 *  - --check：0=干净，3=规范告警（stderr 逐行解析），1=解析失败，其它=异常。
 *  - 编译：0=成功，非 0=失败。
 */

import { spawn } from 'node:child_process';
import type { LintIssue } from '../../shared/ipc';

interface ProcessResult {
  code: number | null;
  stdout: string;
  stderr: string;
}

const WARN_PREFIX = /^\[csd2csb\]\[WARN\]\[([^\]]+)\]\s*(.*)$/;

export class CsdCompilerService {
  private readonly binaryPath: string;

  constructor(binaryPath: string) {
    this.binaryPath = binaryPath;
  }

  /** 校验单个 CSD，返回规范告警列表；解析失败抛错。 */
  async check(csdPath: string): Promise<LintIssue[]> {
    const result = await this.run(['--check', csdPath]);
    if (result.code === 1) {
      throw new Error(`CSD 解析失败：\n${result.stderr || result.stdout}`);
    }
    if (result.code !== 0 && result.code !== 3) {
      throw new Error(`csd2csb 退出码异常（${result.code}）：\n${result.stderr || result.stdout}`);
    }
    return this.parseIssues(result.stderr);
  }

  /** 编译 CSD → CSB，返回编译过程中的规范告警；失败抛错。 */
  async compile(inputCsd: string, outputCsb: string): Promise<LintIssue[]> {
    const result = await this.run([inputCsd, outputCsb]);
    if (result.code !== 0) {
      throw new Error(`编译失败（退出码 ${result.code}）：\n${result.stderr || result.stdout}`);
    }
    return this.parseIssues(result.stderr);
  }

  private parseIssues(stderr: string): LintIssue[] {
    const issues: LintIssue[] = [];
    for (const line of stderr.split(/\r?\n/)) {
      const prefix = WARN_PREFIX.exec(line);
      if (!prefix) continue;
      const rule = prefix[1];
      const rest = prefix[2];
      const detail = /^(.*?)\s*\(([^)]*)\):\s*(.*)$/.exec(rest);
      if (detail) {
        issues.push({ rule, nodeName: detail[1].trim(), ctype: detail[2], message: detail[3] });
      } else {
        issues.push({ rule, nodeName: rest, ctype: '', message: rest });
      }
    }
    return issues;
  }

  private run(args: string[]): Promise<ProcessResult> {
    return new Promise((resolve, reject) => {
      const child = spawn(this.binaryPath, args, { stdio: ['ignore', 'pipe', 'pipe'] });
      let stdout = '';
      let stderr = '';
      child.stdout?.setEncoding('utf8');
      child.stderr?.setEncoding('utf8');
      child.stdout?.on('data', (chunk: string) => { stdout += chunk; });
      child.stderr?.on('data', (chunk: string) => { stderr += chunk; });
      child.on('error', (err) => reject(err));
      child.on('close', (code) => resolve({ code, stdout, stderr }));
    });
  }
}
