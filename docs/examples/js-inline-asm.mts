/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * docs/examples/js-inline-asm.mts
 *
 * Torque-style low-level optimizations in StealifyLang:
 *   1. Host silicon (`cc\`...\`` over LLVM 22): hardware `popcnt` / `ctz`
 *      compiled & cached by SHA-512 in microseconds.
 *   2. Native `b8g-b8g` ISA (`b8gGate` / `b8gAsm`): compiles a `.mts` module
 *      with raw 1-cycle `b8g-b8g` opcodes via `holo-build --target=b8g-b8g`
 *      and executes it on `kernel/b8g-cpu.c`.
 */
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdirSync, writeFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { cc } from '../../interface/stealify-lang/index.mts';

const __dirname = dirname(fileURLToPath(import.meta.url));
const repoRoot = resolve(__dirname, '../..');
const ociBin = resolve(repoRoot, 'compiler/out/oci/bin');

/* 1. Host silicon evil optimization via LLVM 22 inside cc`...` */
const popcount64 = cc<(mask: number) => number>`
  uint64_t popcount64(uint64_t mask) {
    return static_cast<uint64_t>(__builtin_popcountll(mask));
  }
`;
assert.equal(popcount64(0xFF0F), 12);
assert.equal(popcount64(0xFFFF), 16);

/* 2. Native b8g-b8g raw ISA intrinsic (`b8gGate` + `b8gAsm(B8G_OP_XOR=7, r0, r1, r2, 0)`) */
const tmpDir = resolve(repoRoot, 'compiler/out/inline-asm-b8g');
mkdirSync(tmpDir, { recursive: true });
const asmMts = resolve(tmpDir, 'fast-gate.mts');
writeFileSync(
  asmMts,
  `import { b8gGate, b8gAsm, type u32, type u64 } from '../../interface/stealify-lang/types.mts';
export function fastGate(caller: u64, req: u64): u32 {
  return b8gGate(caller, req);
}
export function rawXor(a: u64, b: u64): u64 {
  return b8gAsm(7, 0, 1, 2, 0);
}
`,
  'utf8',
);

const ociOut = resolve(tmpDir, 'fast-gate-oci');
execFileSync(
  resolve(ociBin, 'holo-build.exe'),
  ['--target=b8g-b8g', asmMts, '--module=fast_gate', `--out=${ociOut}`],
  { stdio: 'pipe' },
);

const gateAllow = execFileSync(
  resolve(ociBin, 'holo-run.exe'),
  [ociOut, 'fastGate', '15', '5'],
  { encoding: 'utf8' },
).trim();
const xorOut = execFileSync(
  resolve(ociBin, 'holo-run.exe'),
  [ociOut, 'rawXor', '15', '5'],
  { encoding: 'utf8' },
).trim();

assert.equal(gateAllow, '1');
assert.equal(xorOut, '10');

console.log('[OK] Torque-style inlineAsm verified on BOTH host silicon & b8g-b8g CPU:', {
  llvmPopcount64_0xFF0F: popcount64(0xFF0F),
  b8gGate_15_5: Number(gateAllow),
  b8gAsm_rawXor_15_5: Number(xorOut),
});
