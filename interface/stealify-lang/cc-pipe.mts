/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/stealify-lang/cc-pipe.mts
 *
 * Zero-Disk-Source In-RAM C11 Pipe Compiler for StealifyLang + `lo` (`b8g-lo-abi.h`).
 *
 * Eliminates stamped `.c` / `.h` intermediate files and `-I` include-path fragility:
 *   1. Prepends the freestanding `B8G_LO_ABI_PRELUDE` in RAM.
 *   2. Computes SHA-512 over the exact source stream (CAS hit -> skip compile in < 1 ms).
 *   3. Pipes C11 directly into `b8g-cc.exe -x c -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -DB8G_SHARED -shared - -o <outDll>`.
 *
 * Usage:
 *   node interface/stealify-lang/cc-pipe.mts --selftest
 */
import {
  dirOf,
  existsSync,
  join,
  mkdirSync,
  readFileSync,
  resolve,
  sha512Hex,
  spawn,
  writeFileSync,
} from './host-node.mts';

export const B8G_LO_ABI_PRELUDE = `
#include <stdint.h>
#define B8G_LO_ABI_MAGIC 0x33564742u
#define B8G_LO_ABI_VER   1u
#if defined(_WIN32)
  #define B8G_LO_EXPORT __declspec(dllexport)
#else
  #define B8G_LO_EXPORT __attribute__((visibility("default")))
#endif
typedef struct {
  uint32_t magic;
  uint32_t abi_version;
  uint32_t caps_mask;
  uint32_t arena_min_bytes;
  const char *name;
  const char *oci_ref;
} b8g_lo_info_t;
`.trim();

export interface PipeCompileRequest {
  readonly name: string;
  readonly ociRef: string;
  readonly source: string;
  readonly outDll: string;
  readonly extraFlags?: readonly string[];
}

export interface PipeCompileResult {
  readonly outDll: string;
  readonly sha512: string;
  readonly cached: boolean;
  readonly elapsedMs: number;
}

const HERE = dirOf(import.meta.url);
const REPO_ROOT = resolve(HERE, '..', '..');
const B8G_CC = join(REPO_ROOT, 'compiler', 'out', 'oci', 'bin', 'b8g-cc.exe');

export async function compileLoModuleFromRam(req: PipeCompileRequest): Promise<PipeCompileResult> {
  const t0 = performance.now();
  const fullSource = `${B8G_LO_ABI_PRELUDE}\n\n${req.source}\n`;
  const digest = sha512Hex(fullSource);
  const stampFile = `${req.outDll}.sha512`;

  if (existsSync(req.outDll) && existsSync(stampFile)) {
    const prev = (readFileSync(stampFile, 'utf8') as string).trim();
    if (prev === digest) {
      return {
        outDll: req.outDll,
        sha512: digest,
        cached: true,
        elapsedMs: performance.now() - t0,
      };
    }
  }

  mkdirSync(resolve(req.outDll, '..'), { recursive: true });
  const args = [
    '-x', 'c',
    '-std=c11',
    '-O2',
    '-Wall', '-Wextra', '-Wpedantic', '-Werror',
    '-DB8G_SHARED', '-shared',
    ...(req.extraFlags ?? []),
    '-',
    '-o', req.outDll,
  ];

  await new Promise<void>((res, rej) => {
    const child = spawn(B8G_CC, args, { stdio: ['pipe', 'pipe', 'pipe'] });
    let stderr = '';
    child.stderr.on('data', (d: Buffer) => { stderr += d.toString('utf8'); });
    child.on('error', rej);
    child.on('exit', (code) => {
      if (code === 0) res();
      else rej(new Error(`b8g-cc pipe failed (rc=${code}):\n${stderr}`));
    });
    child.stdin.write(fullSource);
    child.stdin.end();
  });

  writeFileSync(stampFile, `${digest}\n`, 'utf8');
  return {
    outDll: req.outDll,
    sha512: digest,
    cached: false,
    elapsedMs: performance.now() - t0,
  };
}

const IS_MAIN =
  typeof process !== 'undefined' &&
  Array.isArray(process.argv) &&
  (process.argv[1] ?? '').replace(/\\/g, '/').endsWith('/cc-pipe.mts');

if (IS_MAIN && process.argv.includes('--selftest')) {
  const outDll = join(REPO_ROOT, 'compiler', 'out', 'boot', 'b8g-pipe-demo.dll');
  const src = `
static const b8g_lo_info_t kInfo = {
  B8G_LO_ABI_MAGIC, B8G_LO_ABI_VER, 0x01u, 4096u, "b8g-pipe-demo", "b8g/demo/pipe"
};
B8G_LO_EXPORT const b8g_lo_info_t *b8g_mod_info(void) { return &kInfo; }
B8G_LO_EXPORT int32_t b8g_mod_init(void *a, uint64_t n) { (void)a; (void)n; return 1; }
B8G_LO_EXPORT int64_t b8g_mod_step(uint32_t op, uint64_t arg) { return (int64_t)(op + arg); }
B8G_LO_EXPORT void b8g_mod_close(void) {}
`;
  const r1 = await compileLoModuleFromRam({ name: 'b8g-pipe-demo', ociRef: 'b8g/demo/pipe', source: src, outDll });
  const r2 = await compileLoModuleFromRam({ name: 'b8g-pipe-demo', ociRef: 'b8g/demo/pipe', source: src, outDll });
  if (!r2.cached) throw new Error('Expected SHA-512 CAS hit on 2nd compile');
  console.log(
    `[cc-pipe] PASS: zero-disk-source pipe compile -> ${outDll} ` +
    `(cold=${r1.elapsedMs.toFixed(1)}ms, cas-hit=${r2.elapsedMs.toFixed(2)}ms, sha512:${r1.sha512.slice(0, 16)}...)`,
  );
}
