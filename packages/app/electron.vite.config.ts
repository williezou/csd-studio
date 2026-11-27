/**
 * electron-vite 构建配置。
 *
 * 主进程 / preload 走 electron-vite 打包，渲染进程走 Vite + React。
 * `@csdstudio/core` 是纯 TypeScript 源码包（noEmit），此处通过 alias 直接
 * 指向其入口源码参与打包，因此无需发布构建产物，也无需 npm 安装该包。
 */

import { fileURLToPath } from 'node:url';
import react from '@vitejs/plugin-react';
import { defineConfig, externalizeDepsPlugin } from 'electron-vite';

const coreEntry = fileURLToPath(new URL('../core/src/index.ts', import.meta.url));

export default defineConfig({
  main: {
    plugins: [externalizeDepsPlugin()],
    resolve: {
      alias: {
        '@csdstudio/core': coreEntry,
      },
    },
  },
  preload: {
    plugins: [externalizeDepsPlugin()],
  },
  renderer: {
    plugins: [react()],
  },
});
