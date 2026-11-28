/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * docs/examples/js-cc-template.mts
 *
 * Tagged template literal native compilation (`cc\`...\``) with SHA-512 CAS
 * caching and compile-time specialization via `${...}` interpolation.
 */
import assert from 'node:assert/strict';
import { cc } from '../../interface/stealify-lang/index.mts';

/* 1. Single inline native function */
const add = cc<(a: number, b: number) => number>`
  int64_t add(int64_t a, int64_t b) { return a + b; }
`;
assert.equal(add(40, 2), 42);

/* 2. Parameterized compile-time specialization (LLVM -O2 folds ${factor}!) */
const makeScaler = (factor: number) => cc<(x: number) => number>`
  int64_t scale(int64_t x) { return x * ${factor}; }
`;

const triple = makeScaler(3);
const tenX = makeScaler(10);
assert.equal(triple(14), 42);
assert.equal(tenX(4), 40);

/* 3. Second call with same template hits SHA-512 cache in < 1 ms */
const t0 = performance.now();
const tripleCached = makeScaler(3);
const cacheMs = performance.now() - t0;
assert.equal(tripleCached(14), 42);

console.log('[OK] cc`...` tagged template native compiler passed:', {
  add: add(40, 2),
  triple: triple(14),
  tenX: tenX(4),
  cacheHitMs: Number(cacheMs.toFixed(3)),
});
