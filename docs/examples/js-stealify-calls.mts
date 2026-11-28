// SPDX-License-Identifier: BSD-3-Clause
//
// docs/examples/js-stealify-calls.mts
//
// Demonstrates intra-module cross-function calls in StealifyLang compiled
// directly to `b8g-b8g` native ISA (`B8G_OP_CALL` / `B8G_OP_RET` with 2-pass
// PC fixup and caller-save register frames on the `c[0]` task arena).

import type { u64 } from '../../interface/stealify-lang/types.mts';

export function doubleIt(x: u64): u64 {
  return x * 2;
}

export function addDoubled(a: u64, b: u64): u64 {
  return doubleIt(a) + doubleIt(b);
}

export function keepCallerLocals(x: u64): u64 {
  let doubled: u64 = doubleIt(x);
  return doubled + x;
}

export function nestedCall(x: u64): u64 {
  return doubleIt(doubleIt(x));
}

export function forwardCall(x: u64): u64 {
  return addPair(x, x);
}

function addPair(a: u64, b: u64): u64 {
  return a + b;
}

export function main(caps: u64): u64 {
  let unused: u64 = caps - caps;
  return doubleIt(21) + unused;
}
