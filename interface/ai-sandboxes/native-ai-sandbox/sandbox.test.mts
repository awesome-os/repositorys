/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * End-to-end test suite for native-ai-sandbox:
 *   1. Sandbox.create + CoW fs + snapshot() / rollback()
 *   2. runJs() + stdout capture + network denial + readOnly denial
 *   3. sandbox-pnpm lockfile parser + mountLockfile()
 *   4. runWasi() executing a real WASI .wasm reading from the CoW sandbox
 *   5. bootVolume() running init.b8g inside bundled b8g-boot.wasm (15 KB)
 */
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Sandbox } from './index.mts';
import { mountLockfile } from './sandbox-pnpm.mts';
import { runSandboxedNode } from './sandbox-node.mts';

const __dirname = dirname(fileURLToPath(import.meta.url));
const repoRoot = resolve(__dirname, '../../..');

/* 1. CoW FS + instant snapshot/rollback */
const sb = await Sandbox.create({ files: { '/seed.txt': 'immutable-seed' } });
assert.equal(sb.fs.readFile('/seed.txt', 'utf8'), 'immutable-seed');

const snap0 = sb.snapshot();
sb.fs.writeFile('/ai.txt', 'ai-wrote-this');
sb.fs.unlink('/seed.txt');
assert.equal(sb.fs.exists('/ai.txt'), true);
assert.equal(sb.fs.exists('/seed.txt'), false);

sb.rollback(snap0);
assert.equal(sb.fs.exists('/ai.txt'), false);
assert.equal(sb.fs.readFile('/seed.txt', 'utf8'), 'immutable-seed');
console.log('[pass] 1. CoW FS + instant snapshot/rollback');

/* 2. runJs() + lattice enforcement (network denied, readOnly denied) */
const jsRes = sb.runJs(`
  fs.writeFileSync('/calc.txt', String(21 * 2));
  console.log('result=' + fs.readFileSync('/calc.txt', 'utf8'));
  return 42;
`);
assert.equal(jsRes.ok, true);
assert.equal(jsRes.value, 42);
assert.equal(jsRes.stdout, 'result=42\n');

const netRes = sb.runJs(`fetch('https://example.com')`);
assert.equal(netRes.ok, false);
assert.match(netRes.error ?? '', /network access is disabled/);

const { result: roRes } = await runSandboxedNode(`fs.writeFileSync('/x', 'no')`, { readOnly: true });
assert.equal(roRes.ok, false);
assert.match(roRes.error ?? '', /read-only/);
console.log('[pass] 2. runJs() + fail-closed network & readOnly policies');

/* 3. sandbox-pnpm lockfile projection */
const sampleLock = `lockfileVersion: '9.0'

packages:
  zod@3.24.0:
    resolution: {integrity: sha512-abc123}
  'pypi:numpy@2.2.0':
    resolution: {integrity: sha512-def456}
`;
const parsed = mountLockfile(sb, sampleLock);
assert.equal(parsed.lockfileVersion, '9.0');
assert.equal(parsed.packages.length, 2);
assert.equal(parsed.packages[0].name, 'zod');
assert.equal(parsed.packages[0].ecosystem, 'npm');
assert.equal(parsed.packages[1].ecosystem, 'pypi');
assert.equal(sb.fs.exists('/sandbox.lock.json'), true);
console.log('[pass] 3. sandbox-pnpm lockfile projection (npm + pypi)');

/* 4. Polyglot WASI execution reading CoW sandbox stdout via fd_write */
/* Minimal WASI Preview 1 module: prints "wasi-ok\n" via fd_write(1, iov, 1, nwritten) */
const te = new TextEncoder();
const str = (s: string) => [s.length, ...te.encode(s)];
const section = (id: number, body: number[]) => [id, body.length, ...body];
const code = [
  0x00,                                     /* 0 locals */
  0x41,0x00, 0x41,0x10, 0x36,0x02,0x00,     /* mem[0] = 16 (iov.ptr) */
  0x41,0x04, 0x41,0x08, 0x36,0x02,0x00,     /* mem[4] = 8  (iov.len) */
  0x41,0x01, 0x41,0x00, 0x41,0x01, 0x41,0x08, 0x10,0x00, 0x1a, /* drop(fd_write(1,0,1,8)) */
  0x0b,
];
const minimalWasi = new Uint8Array([
  0x00,0x61,0x73,0x6d, 0x01,0x00,0x00,0x00,
  ...section(1, [0x02, 0x60,0x04,0x7f,0x7f,0x7f,0x7f,0x01,0x7f, 0x60,0x00,0x00]),
  ...section(2, [0x01, ...str('wasi_snapshot_preview1'), ...str('fd_write'), 0x00,0x00]),
  ...section(3, [0x01, 0x01]),
  ...section(5, [0x01, 0x00, 0x01]),
  ...section(7, [0x02, ...str('memory'), 0x02,0x00, ...str('_start'), 0x00,0x01]),
  ...section(10, [0x01, code.length, ...code]),
  ...section(11, [0x01, 0x00, 0x41,0x10,0x0b, ...str('wasi-ok\n')]),
]);
const wasiOut = await sb.runWasi(minimalWasi);
assert.equal(wasiOut.exitCode, 0);
assert.equal(wasiOut.stdout, 'wasi-ok\n');
console.log('[pass] 4. Polyglot WASI execution over CoW sandbox');

/* 5. Boot real init.b8g inside bundled b8g-boot.wasm */
const bootWasm = new Uint8Array(readFileSync(resolve(repoRoot, 'compiler/out/boot/b8g-boot.wasm')));
const initVol = new Uint8Array(readFileSync(resolve(repoRoot, 'compiler/out/boot/init.b8g')));
const bootRes = await sb.bootVolume(bootWasm, initVol);
assert.equal(bootRes.ok, true);
assert.match(bootRes.log, /AwesomeOs B8G boot PASSED!/);
console.log('[pass] 5. Bundled b8g-boot.wasm booted init.b8g (15 KB WASM)');
console.log('ALL 5 native-ai-sandbox TESTS PASSED!');
