/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * index.mts - Outer narrative entry for JS/TS consumers of StealifyLang.
 *
 * Reads top-to-bottom:
 *   1. Re-export public contracts (`./src/types.mts`)
 *   2. Load the native `b8g-abi.node` bridge (`./src/addon-loader.mts`)
 *   3. Load any compiled `COMPONENT_MODULE` as a typed JS/TS object.
 */
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { DEFAULT_ADDON_PATH, loadB8gAbiAddon } from './src/addon-loader.mts';
import type { StealifyDemoComponent } from './types.mts';

export { B8G_DISPLAY, B8G_POLICY_OK } from './types.mts';
export type { B8gAbiAddon, StealifyDemoComponent } from './types.mts';
export { DEFAULT_ADDON_PATH, loadB8gAbiAddon } from './src/addon-loader.mts';
export { cc } from './src/cc-tag.mts';
export { b8g } from './src/b8g-tag.mts';

const __dirname = dirname(fileURLToPath(import.meta.url));

export function loadComponent<T extends Record<string, unknown>>(
  libraryPath: string,
  moduleName: string,
  addonPath: string = DEFAULT_ADDON_PATH,
): T {
  return loadB8gAbiAddon(addonPath).loadComponent<T>(libraryPath, moduleName);
}

export function loadStealifyDemo(
  dllPath: string = resolve(__dirname, 'stealify-demo.dll'),
): StealifyDemoComponent {
  return loadComponent<StealifyDemoComponent>(dllPath, 'stealify_demo');
}
