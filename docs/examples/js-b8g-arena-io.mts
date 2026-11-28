/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * docs/examples/js-b8g-arena-io.mts
 *
 * Proves hardware-checked capability memory (`b8gStore` / `b8gLoad` / `b8gWipe`)
 * and live Mode B ring I/O (`b8gKick`) running from pure StealifyLang `.mts`
 * compiled directly to a zero-C `b8g-b8g` OCI Mem-Container!
 */
import assert from 'node:assert/strict';
import { execFileSync, spawnSync } from 'node:child_process';
import { mkdirSync, writeFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = dirname(fileURLToPath(import.meta.url));
const repoRoot = resolve(__dirname, '../..');
const ociBin = resolve(repoRoot, 'compiler/out/oci/bin');

const tmpDir = resolve(repoRoot, 'compiler/out/arena-io-b8g');
mkdirSync(tmpDir, { recursive: true });
const srcPath = resolve(tmpDir, 'arena-io.mts');
writeFileSync(
  srcPath,
  `import { b8gLoad, b8gStore, b8gWipe, b8gKick, type u32, type u64 } from '../../interface/stealify-lang/types.mts';

export function storeAndLoad(offset: u64, value: u64): u64 {
  let stored: u64 = b8gStore(0, offset, value);
  return b8gLoad(0, offset) + stored - stored;
}

export function kickRing(): u32 {
  return b8gKick(1);
}

export function wipeThenTrap(offset: u64): u64 {
  let z: u32 = b8gWipe(0);
  return b8gLoad(0, offset) + z;
}
`,
  'utf8',
);

const ociOut = resolve(tmpDir, 'arena-io-oci');
execFileSync(
  resolve(ociBin, 'holo-build.exe'),
  ['--target=b8g-b8g', srcPath, '--module=arena_io', `--out=${ociOut}`],
  { stdio: 'pipe' },
);

const loaded = execFileSync(
  resolve(ociBin, 'holo-run.exe'),
  [ociOut, 'storeAndLoad', '16', '1337'],
  { encoding: 'utf8' },
).trim();
assert.equal(loaded, '1337');

const kicked = execFileSync(
  resolve(ociBin, 'holo-run.exe'),
  [ociOut, 'kickRing'],
  { encoding: 'utf8' },
).trim();
assert.equal(kicked, '1');

/* Out-of-bounds load (> 4096) MUST trap with B8G_TRAP_CAP_BOUNDS (3) */
const oob = spawnSync(resolve(ociBin, 'holo-run.exe'), [ociOut, 'storeAndLoad', '8192', '1'], {
  encoding: 'utf8',
});
assert.notEqual(oob.status, 0);
assert.match(oob.stderr, /CPU trap 3/);

/* Load after b8gWipe(0) MUST trap with B8G_TRAP_CAP_TAG (2) */
const uaf = spawnSync(resolve(ociBin, 'holo-run.exe'), [ociOut, 'wipeThenTrap', '16'], {
  encoding: 'utf8',
});
assert.notEqual(uaf.status, 0);
assert.match(uaf.stderr, /CPU trap 2/);

console.log('[OK] b8g-b8g hardware capability memory + live Mode B ring KICK verified:', {
  storeAndLoad_16_1337: Number(loaded),
  kickRing_drained: Number(kicked),
  oobTrap: 'B8G_TRAP_CAP_BOUNDS (3)',
  postWipeTrap: 'B8G_TRAP_CAP_TAG (2)',
});
