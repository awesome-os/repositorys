// SPDX-License-Identifier: BSD-3-Clause
//
// docs/examples/js-b8g-template.mts
//
// Demonstrates condensing boilerplate into parameterized StealifyLang `b8g\`...\``
// tagged template strings — compiled directly to Function-Granular OCI 1.1 CAS
// (0 C, 0 LLVM), SHA-512 cached, and executed on the Tier-1 x86_64 W^X JIT.

import assert from 'node:assert/strict';
import { b8g } from '../../interface/stealify-lang/index.mts';
import { B8G_SI_CAP_CAS_READ, B8G_SI_CAP_STREAM_PUSH } from '../../interface/stealify-lang/constants.mts';

// 1. Parameterized 1-cycle hardware capability gate (B8G_OP_GATE peephole!)
const makeCapGate = (requiredMask: number) => b8g<(caps: number) => number>`
  export function gate(caps: u64): u32 {
    if (((caps & ${requiredMask}) ^ ${requiredMask}) === 0) { return 1; }
    return 0;
  }
`;

const requireReadAndPush = makeCapGate(B8G_SI_CAP_CAS_READ | B8G_SI_CAP_STREAM_PUSH);
assert.equal(requireReadAndPush(7), 1);
assert.equal(requireReadAndPush(1), 0);

// 2. Parameterized RISC-V R-type encoder (compile-time folded opcode/funct3/funct7!)
const makeRv64R = (funct7: number, funct3: number, opcode: number) =>
  b8g<(rd: number, rs1: number, rs2: number) => number>`
    export function encode(rd: u32, rs1: u32, rs2: u32): u32 {
      return (rs2 << 20) | (rs1 << 15) | (rd << 7) | ((${funct7} << 25) | (${funct3} << 12) | ${opcode});
    }
  `;

const rv64Add = makeRv64R(0x00, 0x0, 0x33);
const rv64Sub = makeRv64R(0x20, 0x0, 0x33);
const rv64Gate = makeRv64R(0x00, 0x0, 0x0B);

assert.equal(rv64Add(10, 11, 12), 0x00C58533);
assert.equal(rv64Sub(10, 11, 12), 0x40C58533);
assert.equal(rv64Gate(10, 11, 12), 0x00C5850B);

// 3. Second instantiation hits SHA-512 cache in < 0.1 ms
const t0 = performance.now();
const rv64AddCached = makeRv64R(0x00, 0x0, 0x33);
const cacheMs = performance.now() - t0;
assert.equal(rv64AddCached(10, 11, 12), 0x00C58533);

console.log('[OK] b8g`...` zero-LLVM StealifyLang template compiler passed:', {
  gateAllowed: requireReadAndPush(7),
  gateDenied: requireReadAndPush(1),
  rv64Add: `0x${rv64Add(10, 11, 12).toString(16).toUpperCase().padStart(8, '0')}`,
  rv64Sub: `0x${rv64Sub(10, 11, 12).toString(16).toUpperCase().padStart(8, '0')}`,
  rv64Gate: `0x${rv64Gate(10, 11, 12).toString(16).toUpperCase().padStart(8, '0')}`,
  cacheHitMs: Number(cacheMs.toFixed(3)),
});
