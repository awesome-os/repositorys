/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * compiler/holo-compiler/sha512.mts
 *
 * Pure StealifyLang SHA-2 / CAS hashing primitives corresponding to
 * `src/oci/sha512.h`. Every export is a standalone leaf function with
 * 32-bit masked operations (`& 0xFFFFFFFF`) and sign-extension-safe shift
 * masks so Node.js ESM and Tier-1 x86_64 JIT (`application/vnd.b8g.fn.v1`)
 * match 100% bit-for-bit across the full 32-bit unsigned domain.
 */
import type { u32, u64 } from '../../interface/stealify-lang/types.mts';

export const SHA512_BLOCK_BYTES: u32 = 128;
export const SHA512_DIGEST_BYTES: u32 = 64;
export const SHA512_HEX_BYTES: u32 = 128;
export const SHA512_ROUNDS: u32 = 80;
export const DJB2_INIT: u32 = 5381;

export function rotr32(x: u32, n: u32): u32 {
  let v: u32 = x & 0xFFFFFFFF;
  let s: u32 = n & 31;
  if (s === 0) {
    return v;
  }
  let inv: u32 = 32 - s;
  let loMask: u32 = ((1 << inv) - 1) & 0xFFFFFFFF;
  return (((v >> s) & loMask) | ((v << inv) & 0xFFFFFFFF)) & 0xFFFFFFFF;
}

export function shaCh32(x: u32, y: u32, z: u32): u32 {
  let vx: u32 = x & 0xFFFFFFFF;
  let vy: u32 = y & 0xFFFFFFFF;
  let vz: u32 = z & 0xFFFFFFFF;
  return ((vx & vy) ^ ((vx ^ 0xFFFFFFFF) & vz)) & 0xFFFFFFFF;
}

export function shaMaj32(x: u32, y: u32, z: u32): u32 {
  let vx: u32 = x & 0xFFFFFFFF;
  let vy: u32 = y & 0xFFFFFFFF;
  let vz: u32 = z & 0xFFFFFFFF;
  return ((vx & vy) ^ (vx & vz) ^ (vy & vz)) & 0xFFFFFFFF;
}

export function shaSigma0_32(x: u32): u32 {
  let v: u32 = x & 0xFFFFFFFF;
  let a: u32 = (v >> 2) & 0x3FFFFFFF;
  let b: u32 = (v >> 13) & 0x0007FFFF;
  let c: u32 = (v >> 22) & 0x000003FF;
  let r: u32 = (a | (v << 30)) ^ (b | (v << 19)) ^ (c | (v << 10));
  return r & 0xFFFFFFFF;
}

export function shaSigma1_32(x: u32): u32 {
  let v: u32 = x & 0xFFFFFFFF;
  let a: u32 = (v >> 6) & 0x03FFFFFF;
  let b: u32 = (v >> 11) & 0x001FFFFF;
  let c: u32 = (v >> 25) & 0x0000007F;
  let r: u32 = (a | (v << 26)) ^ (b | (v << 21)) ^ (c | (v << 7));
  return r & 0xFFFFFFFF;
}

export function djb2Step32(hash: u32, byteVal: u32): u32 {
  let h: u32 = hash & 0xFFFFFFFF;
  let b: u32 = byteVal & 0xFF;
  return (((h << 5) + h) + b) & 0xFFFFFFFF;
}
