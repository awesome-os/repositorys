/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * src/b8g-tag.mts - Zero-LLVM StealifyLang tagged template compiler (`b8g\`...\``).
 *
 * Compiles inline StealifyLang `.mts` template strings directly via
 * `holo-build --target=b8g-b8g` into Function-Granular OCI 1.1 CAS blobs
 * (cached by SHA-512 in `.awesome-oci/b8g-cache/<hash16>/`) and executes them
 * on the Tier-1 x86_64 W^X JIT (`holo-run`).
 *
 * Eliminates repetitive boilerplate by specializing gates, adapters, and
 * ring validators at compile time via `${...}` interpolation.
 */
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, writeFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = dirname(fileURLToPath(import.meta.url));
const repoRoot = resolve(__dirname, '../../..');
const stealifyDir = resolve(__dirname, '..');
const cacheRoot = resolve(stealifyDir, '.awesome-oci/b8g-cache');
const exeExt = process.platform === 'win32' ? '.exe' : '';
const holoBuildBin = resolve(repoRoot, `compiler/out/oci/bin/holo-build${exeExt}`);
const holoRunBin = resolve(repoRoot, `compiler/out/oci/bin/holo-run${exeExt}`);

const compiledCache = new Map<string, unknown>();

function renderTemplate(strings: TemplateStringsArray, values: readonly unknown[]): string {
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

export function b8g<T = unknown>(
  strings: TemplateStringsArray,
  ...values: unknown[]
): T {
  const userSource = renderTemplate(strings, values);
  const hash = createHash('sha512').update(userSource).digest('hex').slice(0, 16);
  const cached = compiledCache.get(hash);
  if (cached !== undefined) return cached as T;

  const modName = `b8g_${hash}`;
  const modDir = resolve(cacheRoot, hash);
  const srcPath = resolve(modDir, `${modName}.mts`);
  const ociDir = resolve(modDir, 'oci');
  const manifestPath = resolve(ociDir, 'manifest.json');

  const fnNames = extractExportedFnNames(userSource);
  if (fnNames.length === 0) {
    throw new Error('b8g`...`: template must export at least one `export function`');
  }

  if (!existsSync(manifestPath)) {
    mkdirSync(modDir, { recursive: true });
    writeFileSync(srcPath, `${userSource}\n`, 'utf8');
    execFileSync(
      holoBuildBin,
      ['--target=b8g-b8g', `--module=${modName}`, `--out=${ociDir}`, srcPath],
      { cwd: repoRoot, stdio: 'pipe' },
    );
  }

  const makeInvoker = (fnName: string) => (...args: number[]): number => {
    const out = execFileSync(
      holoRunBin,
      [ociDir, fnName, ...args.map((a) => String(a >>> 0))],
      { cwd: repoRoot, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] },
    ).trim();
    return Number(out);
  };

  const result = (
    fnNames.length === 1
      ? makeInvoker(fnNames[0])
      : Object.fromEntries(fnNames.map((n) => [n, makeInvoker(n)]))
  ) as T;

  compiledCache.set(hash, result);
  return result;
}
