// SPDX-License-Identifier: BSD-3-Clause
//
// docs/examples/verify-stealify-suite.mts
//
// Zero-dependency Node.js ESM end-to-end parity verifier for StealifyLang:
// compiles each core `.mts` module with `holo-build --target=b8g-b8g`, executes
// every test case on the Tier-1 x86_64 JIT (`holo-run`), and asserts 100%
// bit-exact parity against direct Node.js `await import(...)` execution.

import { execFileSync } from 'node:child_process';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

interface TestCase {
  readonly fn: string;
  readonly args: readonly number[];
  readonly expected: number;
  readonly hex?: boolean;
}

interface ModuleSuite {
  readonly moduleName: string;
  readonly relPath: string;
  readonly cases: readonly TestCase[];
}

const SUITE: readonly ModuleSuite[] = [
  {
    moduleName: 'policy',
    relPath: 'sysroot/policy.mts',
    cases: [
      { fn: 'policyAllowsCaps', args: [7, 5], expected: 1 },
      { fn: 'policyAllowsCaps', args: [5, 7], expected: 0 },
    ],
  },
  {
    moduleName: 'ring-dispatch',
    relPath: 'kernel/ring-dispatch.mts',
    cases: [
      { fn: 'ringCapValid', args: [16], expected: 1 },
      { fn: 'arenaHeaderValid', args: [0x33564742, 3], expected: 1 },
    ],
  },
  {
    moduleName: 'b8g-si',
    relPath: 'sysroot/b8g-si.mts',
    cases: [
      { fn: 'siSliceValid', args: [4096, 1024, 512], expected: 1 },
      { fn: 'siErrStatus', args: [2], expected: 18 },
    ],
  },
  {
    moduleName: 'wasi-host',
    relPath: 'interface/core/wasi/wasi-host.mts',
    cases: [
      { fn: 'wasiStatusToErrno', args: [1], expected: 76 },
      { fn: 'wasiCheckRights', args: [7, 5], expected: 0 },
    ],
  },
  {
    moduleName: 'b8g-cpu',
    relPath: 'kernel/b8g-cpu.mts',
    cases: [
      { fn: 'b8gAluExec', args: [2, 100, 23], expected: 123 },
      { fn: 'b8gAluExec', args: [32, 15, 5], expected: 1 },
    ],
  },
  {
    moduleName: 'rv64-adapter',
    relPath: 'compiler/adapters/rv64-adapter.mts',
    cases: [
      {
        fn: 'b8gToRv64',
        args: [((0x02 << 26) | (1 << 18) | (2 << 14)) >>> 0],
        expected: 0x00C58533,
        hex: true,
      },
    ],
  },
  {
    moduleName: 'x64-adapter',
    relPath: 'compiler/adapters/x64-adapter.mts',
    cases: [
      { fn: 'x64LoadRax', args: [1], expected: 0x08408B49, hex: true },
      { fn: 'x64ShiftRaxCl', args: [9], expected: 0x00E0D348, hex: true },
    ],
  },
  {
    moduleName: 'arm64-adapter',
    relPath: 'compiler/adapters/arm64-adapter.mts',
    cases: [
      { fn: 'b8gToArm64', args: [0x08c48000], expected: 0x8B020023, hex: true },
      { fn: 'b8gToArm64', args: [0xb4000000], expected: 0xD65F03C0, hex: true },
    ],
  },
  {
    moduleName: 'wasm32-adapter',
    relPath: 'compiler/adapters/wasm32-adapter.mts',
    cases: [
      { fn: 'b8gToWasmOpcode', args: [2], expected: 0x7C },
      { fn: 'wasmEncodeUleb14', args: [300], expected: 0x02AC, hex: true },
    ],
  },
  {
    moduleName: 'b8g-kernel',
    relPath: 'kernel/b8g-kernel.mts',
    cases: [
      { fn: 'kernelCapSlotValid', args: [0, 32], expected: 0 },
      { fn: 'kernelGuardHeaderOk', args: [0x42384733, 3, 48, 32], expected: 1 },
    ],
  },
  {
    moduleName: 'holo-index',
    relPath: 'compiler/holo-compiler/holo-index.mts',
    cases: [
      { fn: 'entryOffset', args: [2], expected: 240 },
      { fn: 'poolBoundsOk', args: [2, 240, 64, 304], expected: 1 },
      { fn: 'entryCompare', args: [100, 1, 100, 1], expected: 1 },
      { fn: 'shouldStampBinaryIndex', args: [3, 1200, 0], expected: 0 },
      { fn: 'shouldStampBinaryIndex', args: [128, 1200, 0], expected: 1 },
      { fn: 'shouldStampBinaryIndex', args: [4, 1200, 2], expected: 1 },
    ],
  },
  {
    moduleName: 'sha512',
    relPath: 'compiler/holo-compiler/sha512.mts',
    cases: [
      { fn: 'rotr32', args: [0x12345678, 8], expected: 0x78123456, hex: true },
      { fn: 'djb2Step32', args: [5381, 65], expected: 177638 },
    ],
  },
  {
    moduleName: 'b8g-c',
    relPath: 'sysroot/b8g-c.mts',
    cases: [
      { fn: 'alignUp32', args: [65, 64], expected: 128 },
      { fn: 'popcount32', args: [0xFF0F], expected: 12 },
    ],
  },
  {
    moduleName: 'stealify-lexer',
    relPath: 'compiler/holo-compiler/stealify-lexer.mts',
    cases: [
      { fn: 'lexHexVal', args: [65], expected: 10 },
      { fn: 'lexBinopPrec', args: [2], expected: 10 },
    ],
  },
  {
    moduleName: 'oci-policy',
    relPath: 'compiler/holo-compiler/oci-policy.mts',
    cases: [
      { fn: 'ociTransportAllowed', args: [0xFF], expected: 0 },
      { fn: 'ociContainerRunnable', args: [1, 7, 5, 0], expected: 1 },
    ],
  },
  {
    moduleName: 'js-lifecycle-service',
    relPath: 'docs/examples/js-lifecycle-service.mts',
    cases: [
      { fn: 'handleRequest', args: [10, 12], expected: 42 },
    ],
  },
];

interface ResultRow {
  readonly modulePath: string;
  readonly call: string;
  readonly expected: string;
  readonly jsOut: string;
  readonly jitOut: string;
  readonly ok: boolean;
}

function formatVal(val: number, hex?: boolean): string {
  if (hex) {
    return `0x${(val >>> 0).toString(16).toUpperCase().padStart(8, '0')}`;
  }
  return String(val);
}

function normalizeU32(raw: unknown): number {
  const n = Number(raw);
  return Number.isFinite(n) && n <= 0xFFFFFFFF ? (n >>> 0) : n;
}

function parseHoloRunOutput(stdout: string): number {
  const lines = stdout
    .split(/\r?\n/)
    .map((line) => line.trim())
    .filter((line) => line.length > 0);
  const last = lines[lines.length - 1] ?? '';
  const parsed = Number(last);
  if (!Number.isFinite(parsed)) {
    throw new Error(`Unable to parse holo-run output: ${JSON.stringify(stdout)}`);
  }
  return normalizeU32(parsed);
}

async function main(): Promise<void> {
  const scriptDir = dirname(fileURLToPath(import.meta.url));
  const repoRoot = resolve(scriptDir, '..', '..');
  const exeSuffix = process.platform === 'win32' ? '.exe' : '';
  const holoBuildBin = join(repoRoot, 'compiler', 'out', 'oci', 'bin', `holo-build${exeSuffix}`);
  const holoRunBin = join(repoRoot, 'compiler', 'out', 'oci', 'bin', `holo-run${exeSuffix}`);

  const stageRoot = mkdtempSync(join(tmpdir(), 'stealify-verify-'));
  const rows: ResultRow[] = [];
  let passed = 0;
  let failed = 0;

  try {
    for (const suite of SUITE) {
      const absSrc = join(repoRoot, suite.relPath);
      const ociDir = join(stageRoot, suite.moduleName);

      execFileSync(
        holoBuildBin,
        ['--target=b8g-b8g', absSrc, `--module=${suite.moduleName}`, `--out=${ociDir}`],
        { cwd: repoRoot, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] },
      );

      const mod = (await import(pathToFileURL(absSrc).href)) as Record<
        string,
        (...args: number[]) => number
      >;

      for (const tc of suite.cases) {
        const fnRef = mod[tc.fn];
        if (typeof fnRef !== 'function') {
          throw new Error(`Export '${tc.fn}' not found in ${suite.relPath}`);
        }

        const jsVal = normalizeU32(fnRef(...tc.args));
        const jitStdout = execFileSync(
          holoRunBin,
          [ociDir, tc.fn, ...tc.args.map((arg) => String(arg >>> 0))],
          { cwd: repoRoot, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] },
        );
        const jitVal = parseHoloRunOutput(jitStdout);
        const expVal = normalizeU32(tc.expected);
        const ok = jsVal === expVal && jitVal === expVal && jsVal === jitVal;

        if (ok) {
          passed++;
        } else {
          failed++;
        }

        const argsLabel = tc.args
          .map((a) => (a > 0xFFFF ? `0x${(a >>> 0).toString(16).toUpperCase()}` : String(a)))
          .join(', ');

        rows.push({
          modulePath: suite.relPath,
          call: `${tc.fn}(${argsLabel})`,
          expected: formatVal(expVal, tc.hex),
          jsOut: formatVal(jsVal, tc.hex),
          jitOut: formatVal(jitVal, tc.hex),
          ok,
        });
      }
    }
  } finally {
    rmSync(stageRoot, { recursive: true, force: true });
  }

  const headers = ['STATUS', 'MODULE', 'CALL', 'EXPECTED', 'NODE.JS', 'HOLO-JIT'];
  const tableRows = rows.map((r) => [
    r.ok ? 'PASS' : 'FAIL',
    r.modulePath,
    r.call,
    r.expected,
    r.jsOut,
    r.jitOut,
  ]);
  const widths = headers.map((h, i) =>
    Math.max(h.length, ...tableRows.map((row) => row[i].length)),
  );
  const fmtRow = (cols: readonly string[]): string =>
    cols.map((c, i) => c.padEnd(widths[i])).join('  ');
  const sep = widths.map((w) => '-'.repeat(w)).join('  ');

  console.log('');
  console.log('StealifyLang End-to-End Parity Verification (Node.js ESM vs holo-build/holo-run Tier-1 JIT)');
  console.log(sep);
  console.log(fmtRow(headers));
  console.log(sep);
  for (const row of tableRows) {
    console.log(fmtRow(row));
  }
  console.log(sep);
  console.log(`TOTAL: ${passed + failed} checks | ${passed} passed | ${failed} failed (${SUITE.length} modules)`);
  console.log('');

  if (failed > 0) {
    process.exitCode = 1;
  }
}

await main();
