/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * src/addon-loader.mts - Locates and loads the native `b8g-abi.node` bridge.
 */
import { createRequire } from 'node:module';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import type { B8gAbiAddon } from '../types.mts';

const __dirname = dirname(fileURLToPath(import.meta.url));
const require = createRequire(import.meta.url);

export const DEFAULT_ADDON_PATH = resolve(
  __dirname,
  '../../core/b8g-kernel/nodejs/b8g-abi.node',
);

export function loadB8gAbiAddon(
  addonPath: string = DEFAULT_ADDON_PATH,
): B8gAbiAddon {
  return require(addonPath) as B8gAbiAddon;
}
