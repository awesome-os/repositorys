/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * Live end-to-end verification:
 *   Node.js -> b8g-abi.node -> stealify-demo.dll (StealifyLang C++20 subset)
 *   Node.js -> b8g-abi.node -> demo.dll (C11 vertical slice component)
 */
import assert from 'node:assert/strict';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import {
  B8G_DISPLAY,
  B8G_POLICY_OK,
  loadB8gAbiAddon,
  loadComponent,
  loadStealifyDemo,
} from './index.mts';

const __dirname = dirname(fileURLToPath(import.meta.url));

const addon = loadB8gAbiAddon();
assert.equal(addon.abiVersion, 2, 'b8g-abi.node must report Component ABI v2');

const stealify = loadStealifyDemo();
assert.equal(stealify.version, 1);
assert.equal(stealify.lang, 'stealify-cpp20-subset');
assert.equal(stealify.capCount, 2);
assert.equal(stealify.add(40, 2), 42);
assert.equal(stealify.policyMeetMask(0b1111, 0b0101), 0b0101);
assert.equal(
  stealify.checkAdmissibility(0b1111, 0b0101, B8G_DISPLAY.SECTIUM_ART, B8G_DISPLAY.INTERACTIVE),
  B8G_POLICY_OK,
);
assert.notEqual(
  stealify.checkAdmissibility(0b0001, 0b0101, B8G_DISPLAY.HEADLESS, B8G_DISPLAY.SECTIUM_ART),
  B8G_POLICY_OK,
);
assert.equal(stealify.greet('js-coder'), 'stealify:js-coder');

interface C11DemoComponent extends Record<string, unknown> {
  readonly version: number;
  add(a: number, b: number): number;
}

const c11Demo = loadComponent<C11DemoComponent>(
  resolve(__dirname, '../core/b8g-kernel/example/demo.dll'),
  'demo',
);
assert.equal(c11Demo.version, 1);
assert.equal(c11Demo.add(100, 23), 123);

console.log('[OK] b8g-abi.node -> stealify-demo.dll + demo.dll passed all assertions:', {
  abiVersion: addon.abiVersion,
  lang: stealify.lang,
  capCount: stealify.capCount,
  add: stealify.add(40, 2),
  greet: stealify.greet('js-coder'),
  c11DemoAdd: c11Demo.add(100, 23),
});
