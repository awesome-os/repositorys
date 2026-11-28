/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * src/b8g-tag.mts - Zero-LLVM, zero-`node:*` StealifyLang tagged template
 * compiler (`b8g\`...\``) backed by the in-process `holo_jit` native component.
 *
 * Compiles and executes inline StealifyLang `.mts` template strings directly
 * in-process on the Tier-1 x86_64 W^X JIT via `b8g-abi.node` (`holo_jit`),
 * with zero subprocess spawning and zero `node:*` imports.
 */
import { loadB8gAbiAddon } from './addon-loader.mts';

export interface HoloJitComponent extends Record<string, unknown> {
  evalB8g(
    source: string,
    fnName: string,
    a0: number,
    a1: number,
    a2: number,
  ): number;
  sha512Hex(text: string): string;
}

const isNonWin32 =
  typeof process !== 'undefined' && process.platform !== 'win32';
const libExt = isNonWin32 ? '.so' : '.dll';

function urlToNativePath(url: URL): string {
  const decoded = decodeURIComponent(url.pathname);
  return !isNonWin32 && /^\/[A-Za-z]:/.test(decoded)
    ? decoded.slice(1)
    : decoded;
}

const holoJitLibPath = urlToNativePath(
  new URL(`../../../compiler/out/oci/bin/holo-jit${libExt}`, import.meta.url),
);

let cachedHoloJit: HoloJitComponent | null = null;
const compiledCache = new Map<string, unknown>();

function getHoloJit(): HoloJitComponent {
  if (cachedHoloJit === null) {
    const addon = loadB8gAbiAddon();
    cachedHoloJit = addon.loadComponent<HoloJitComponent>(
      holoJitLibPath,
      'holo_jit',
    );
  }
  return cachedHoloJit;
}

function renderTemplate(
  strings: TemplateStringsArray,
  values: readonly unknown[],
): string {
  let out = '';
  for (let i = 0; i < strings.length; i++) {
    out += strings[i];
    if (i < values.length) out += String(values[i]);
  }
  return out.trim();
}

function extractExportedFnNames(source: string): string[] {
  const names: string[] = [];
  const re = /export\s+function\s+([A-Za-z_][A-Za-z0-9_]*)\s*\(/g;
  let m: RegExpExecArray | null;
  while ((m = re.exec(source)) !== null) {
    names.push(m[1]);
  }
  return names;
}

export function sha512Hex(text: string): string {
  return getHoloJit().sha512Hex(text);
}

export function b8g<T = unknown>(
  strings: TemplateStringsArray,
  ...values: unknown[]
): T {
  const userSource = renderTemplate(strings, values);
  const cached = compiledCache.get(userSource);
  if (cached !== undefined) return cached as T;

  const fnNames = extractExportedFnNames(userSource);
  if (fnNames.length === 0) {
    throw new Error(
      'b8g`...`: template must export at least one `export function`',
    );
  }

  const holoJit = getHoloJit();
  const makeInvoker =
    (fnName: string) =>
    (a0 = 0, a1 = 0, a2 = 0): number =>
      holoJit.evalB8g(userSource, fnName, a0 ?? 0, a1 ?? 0, a2 ?? 0);

  const result = (
    fnNames.length === 1
      ? makeInvoker(fnNames[0])
      : Object.fromEntries(fnNames.map((n) => [n, makeInvoker(n)]))
  ) as T;

  compiledCache.set(userSource, result);
  return result;
}
