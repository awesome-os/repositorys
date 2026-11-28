/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * templates/policy-guard.mts - Masterpiece Template 1:
 * Capability-Gated Execution Policy & Constant-Time Guard.
 *
 * Replaces duplicated C/C++ policy & guard boilerplate across
 * `sysroot/src/policy-*.h`, `stealify-lang/src/policy.hpp`, and `oci-run.h`.
 */
import type { u32, u64 } from '../types.mts';

export const GATE_ALLOW: u32 = 0;
export const GATE_DENY: u32 = 1;
export const GATE_REVOKED: u32 = 2;

export function meetMask(callerMask: u64, reqMask: u64): u64 {
  return callerMask & reqMask;
}

export function allowsCaps(callerMask: u64, reqMask: u64): u32 {
  if (((callerMask & reqMask) ^ reqMask) === 0) {
    return 1;
  }
  return 0;
}

export function evaluateGuard(
  effectiveMask: u64,
  requiredMask: u64,
  lock: u64,
  revokedLock: u64,
): u32 {
  if (lock !== 0 && lock === revokedLock) {
    return GATE_REVOKED;
  }
  if (allowsCaps(effectiveMask, requiredMask) === 1) {
    return GATE_ALLOW;
  }
  return GATE_DENY;
}
