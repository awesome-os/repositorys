/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * sysroot/b8g-si.mts
 *
 * Pure, auditable, zero-@ StealifyLang implementation of the B8G-SI
 * capability, bounds, transfer, PRNG, and status leaf primitives.
 *
 * Mirrors the freestanding C11 semantics of `sysroot/b8g-si.c` while
 * compiling each exported leaf function into an independent
 * `application/vnd.b8g.fn.v1` CAS blob on the Tier-1 x86_64 JIT.
 */
import type { u32, u64 } from '../interface/stealify-lang/types.mts';
import {
  B8G_SI_CAP_CAS_READ,
  B8G_SI_CAP_ENTROPY,
  B8G_SI_CAP_RELEASE,
  B8G_SI_CAP_STREAM_PULL,
  B8G_SI_CAP_STREAM_PUSH,
  B8G_SI_CAP_TIME,
  B8G_SI_OP_CAS_READ,
  B8G_SI_OP_ENTROPY,
  B8G_SI_OP_RELEASE,
  B8G_SI_OP_STREAM_PULL,
  B8G_SI_OP_STREAM_PUSH,
  B8G_SI_OP_TIME_NOW,
  B8G_STATUS_USER,
} from '../interface/stealify-lang/constants.mts';

/**
 * Overflow-safe guest memory slice validation.
 * Returns 1 if `off <= memLen && len <= (memLen - off)`, else 0.
 */
export function siSliceValid(memLen: u64, off: u64, len: u64): u32 {
  if (off > memLen) {
    return 0;
  }
  let rem: u64 = memLen - off;
  if (len <= rem) {
    return 1;
  }
  return 0;
}

/**
 * Clamps a requested transfer length against available buffer/blob capacity.
 * Returns `avail` if `avail < req`, otherwise `req`.
 */
export function siClampTransfer(avail: u64, req: u64): u64 {
  if (avail < req) {
    return avail;
  }
  return req;
}

/**
 * Maps a B8G-SI verb opcode to its required `B8G_SI_CAP_*` capability bitmask,
 * or 0 if the opcode is unrecognized.
 */
export function siCapForOp(op: u32): u64 {
  if (op === B8G_SI_OP_CAS_READ) {
    return B8G_SI_CAP_CAS_READ;
  }
  if (op === B8G_SI_OP_STREAM_PUSH) {
    return B8G_SI_CAP_STREAM_PUSH;
  }
  if (op === B8G_SI_OP_STREAM_PULL) {
    return B8G_SI_CAP_STREAM_PULL;
  }
  if (op === B8G_SI_OP_TIME_NOW) {
    return B8G_SI_CAP_TIME;
  }
  if (op === B8G_SI_OP_ENTROPY) {
    return B8G_SI_CAP_ENTROPY;
  }
  if (op === B8G_SI_OP_RELEASE) {
    return B8G_SI_CAP_RELEASE;
  }
  return 0;
}

/**
 * Deterministic 31-bit masked xorshift PRNG step (`& 0x7FFFFFFF`) so JS
 * signed 32-bit bitwise ops and `b8g-b8g` 64-bit registers match bit-for-bit.
 */
export function siPrngNext32(state: u32): u32 {
  let x: u32 = state & 0x7FFFFFFF;
  if (x === 0) {
    x = 1;
  }
  x = x ^ ((x << 13) & 0x7FFFFFFF);
  x = x ^ (x >> 7);
  x = x ^ ((x << 17) & 0x7FFFFFFF);
  return x;
}

/**
 * Encodes a B8G-SI user error code into the ring completion status namespace.
 */
export function siErrStatus(errCode: u32): u32 {
  return B8G_STATUS_USER + errCode;
}

/**
 * Checks whether `grantedCaps` contains the required `B8G_SI_CAP_*` bitmask
 * for `op`. Returns 1 if allowed, 0 if denied or opcode is unknown.
 */
export function siOpAllowed(grantedCaps: u64, op: u32): u32 {
  let req: u64 = 0;
  if (op === B8G_SI_OP_CAS_READ) {
    req = B8G_SI_CAP_CAS_READ;
  }
  if (op === B8G_SI_OP_STREAM_PUSH) {
    req = B8G_SI_CAP_STREAM_PUSH;
  }
  if (op === B8G_SI_OP_STREAM_PULL) {
    req = B8G_SI_CAP_STREAM_PULL;
  }
  if (op === B8G_SI_OP_TIME_NOW) {
    req = B8G_SI_CAP_TIME;
  }
  if (op === B8G_SI_OP_ENTROPY) {
    req = B8G_SI_CAP_ENTROPY;
  }
  if (op === B8G_SI_OP_RELEASE) {
    req = B8G_SI_CAP_RELEASE;
  }
  if (req === 0) {
    return 0;
  }
  if ((grantedCaps & req) === req) {
    return 1;
  }
  return 0;
}
