/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * sysroot/b8g-c.mts
 *
 * Pure, auditable, zero-@ StealifyLang freestanding zero-libc bit, memory,
 * and alignment leaf primitives accompanying `sysroot/include/b8g-c.h`.
 *
 * Compiles each exported leaf function into an independent
 * `application/vnd.b8g.fn.v1` CAS blob on the Tier-1 x86_64 JIT and executes
 * identically in Node.js dev mode.
 */
import type { u32, u64 } from '../interface/stealify-lang/types.mts';

/**
 * Rounds `val` up to the next multiple of power-of-two `align` (32-bit safe).
 */
export function alignUp32(val: u32, align: u32): u32 {
  let mask: u32 = align - 1;
  return (val + mask) & (mask ^ 0xFFFFFFFF);
}

/**
 * Rounds `val` down to the previous multiple of power-of-two `align` (32-bit safe).
 */
export function alignDown32(val: u32, align: u32): u32 {
  let mask: u32 = align - 1;
  return val & (mask ^ 0xFFFFFFFF);
}

/**
 * Returns 1 if `x` is a non-zero power of two, otherwise 0.
 */
export function isPowerOfTwo(x: u32): u32 {
  if (x === 0) {
    return 0;
  }
  if ((x & (x - 1)) === 0) {
    return 1;
  }
  return 0;
}

/**
 * Counts the number of set bits (Hamming weight) in the lower 32 bits of `x`.
 */
export function popcount32(x: u32): u32 {
  let c: u32 = 0;
  let v: u32 = x & 0xFFFFFFFF;
  while (v !== 0) {
    v = v & (v - 1);
    c = c + 1;
  }
  return c;
}

/**
 * Clamps `val` into the inclusive range `[lo, hi]`.
 */
export function clampU32(val: u32, lo: u32, hi: u32): u32 {
  if (val < lo) {
    return lo;
  }
  if (val > hi) {
    return hi;
  }
  return val;
}

/**
 * Returns the smaller of `a` and `b`.
 */
export function minU32(a: u32, b: u32): u32 {
  if (a < b) {
    return a;
  }
  return b;
}

/**
 * Returns the larger of `a` and `b`.
 */
export function maxU32(a: u32, b: u32): u32 {
  if (a > b) {
    return a;
  }
  return b;
}
