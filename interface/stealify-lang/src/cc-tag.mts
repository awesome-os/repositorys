/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * src/cc-tag.mts - Tagged template literal native compiler (`cc\`...\``).
 *
 * Compiles inline C++20 StealifyLang snippets once via self-hosted `b8g-cc`,
 * caches them by SHA-512 in `.awesome-oci/cc-cache/<hash16>/`, and loads the
 * native function(s) directly into JS via `b8g-abi.node`.
 *
 * Example:
 *   const makeScaler = (factor: number) => cc<(x: number) => number>`
 *     int64_t scale(int64_t x) { return x * ${factor}; }
 *   `;
 *   makeScaler(3)(14); // => 42
 */
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, writeFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { loadB8gAbiAddon } from './addon-loader.mts';

const __dirname = dirname(fileURLToPath(import.meta.url));
const repoRoot = resolve(__dirname, '../../..');
const stealifyDir = resolve(__dirname, '..');
const cacheRoot = resolve(stealifyDir, '.awesome-oci/cc-cache');
const b8gCcPath = resolve(
  repoRoot,
  process.platform === 'win32'
    ? 'compiler/out/oci/bin/b8g-cc.exe'
    : 'compiler/out/oci/bin/b8g-cc',
);

const loadedCache = new Map<string, unknown>();

function renderTemplate(strings: TemplateStringsArray, values: readonly unknown[]): string {
  let out = '';
  for (let i = 0; i < strings.length; i++) {
    out += strings[i];
    if (i < values.length) out += String(values[i]);
  }
  return out.trim();
}

function extractFunctionNames(source: string): string[] {
  const names: string[] = [];
  const re =
    /(?:^|\n)\s*(?:static\s+)?(?:inline\s+)?(?:const\s+)?(?:void|bool|int32_t|uint32_t|int64_t|uint64_t|double|char\s*\*)\s+([A-Za-z_][A-Za-z0-9_]*)\s*\([^;]*\)\s*\{/g;
  let m: RegExpExecArray | null;
  while ((m = re.exec(source)) !== null) {
    names.push(m[1]);
  }
  return names;
}

export function cc<T = unknown>(
  strings: TemplateStringsArray,
  ...values: unknown[]
): T {
  const userSource = renderTemplate(strings, values);
  const hash = createHash('sha512').update(userSource).digest('hex').slice(0, 16);
  const cached = loadedCache.get(hash);
  if (cached !== undefined) return cached as T;

  const modName = `cc_${hash}`;
  const modDir = resolve(cacheRoot, hash);
  const srcPath = resolve(modDir, `${modName}.cpp`);
  const libExt = process.platform === 'win32' ? '.dll' : '.so';
  const libPath = resolve(modDir, `${modName}${libExt}`);

  const fnNames = extractFunctionNames(userSource);
  if (!existsSync(libPath)) {
    mkdirSync(modDir, { recursive: true });
    const hasManualModule =
      userSource.includes('STEALIFY_MODULE(') || userSource.includes('COMPONENT_MODULE(');
    const wrapped = hasManualModule
      ? `#include "stealify.hpp"\n${userSource}\n`
      : [
          '#include "stealify.hpp"',
          'namespace {',
          userSource,
          '} // namespace',
          `STEALIFY_MODULE(${modName}, mod) {`,
          ...fnNames.map((fn) => `  mod.fn<${fn}>("${fn}");`),
          '}',
          '',
        ].join('\n');

    writeFileSync(srcPath, wrapped, 'utf8');
    execFileSync(
      b8gCcPath,
      [
        '--b8g-c++',
        '--b8g-component',
        '-std=c++20',
        '-fno-exceptions',
        '-fno-rtti',
        '-O2',
        '-Wall',
        '-Wextra',
        '-Wpedantic',
        '-Werror',
        `-I${stealifyDir}`,
        srcPath,
        '-o',
        libPath,
      ],
      { stdio: 'pipe' },
    );
  }

  const mod = loadB8gAbiAddon().loadComponent<Record<string, unknown>>(libPath, modName);
  const result = (fnNames.length === 1 ? mod[fnNames[0]] : mod) as T;
  loadedCache.set(hash, result);
  return result;
}
