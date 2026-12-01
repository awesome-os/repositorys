/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * docs/examples/js-consume-native.mts
 *
 * End-to-end example for JS/TS developers:
 *   1. Register the Node.js B8G host (`b8g-abi.node`) once at startup.
 *   2. Import the runtime-agnostic `StealifyDemo` class auto-generated from OCI.
 *   3. Call native C++20 methods (`demo.add`, `demo.greet`, `demo.latticeMeetMask`).
 */
import assert from 'node:assert/strict';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { registerB8gNodeHost } from '../../interface/core/b8g-kernel/nodejs/register.mts';

const __dirname = dirname(fileURLToPath(import.meta.url));
const repoRoot = resolve(__dirname, '../..');

registerB8gNodeHost({
  libraries: {
    stealify_demo: resolve(repoRoot, 'interface/stealify-lang/stealify-demo.dll'),
  },
});

const { StealifyDemo, add, greet } = await import(
  '../../interface/stealify-lang/.awesome-oci/stealify-demo/stealify_demo.mts'
);

const demo = new StealifyDemo();
assert.equal(StealifyDemo.module, 'stealify_demo');
assert.equal(StealifyDemo.abiVersion, 2);
assert.equal(demo.version, 1);
assert.equal(demo.lang, 'stealify-cpp20-subset');
assert.equal(demo.capCount, 2);
assert.equal(demo.add(40, 2), 42);
assert.equal(demo.latticeMeetMask(0b1111, 0b0101), 0b0101);
assert.equal(demo.greet('js-ecosystem'), 'stealify:js-ecosystem');
assert.equal(add(20, 22), 42);
assert.equal(greet('functional'), 'stealify:functional');

console.log('[OK] Idiomatic OCI-generated class executed directly in Node.js:', {
  module: StealifyDemo.module,
  digest: StealifyDemo.digest.slice(0, 23) + '...',
  version: demo.version,
  sum: demo.add(40, 2),
  msg: demo.greet('js-ecosystem'),
});
