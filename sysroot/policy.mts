/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * sysroot/policy.mts - Stage-1 StealifyLang rewrite of the B8G Policy Gate.
 *
 * Runs directly as erasable TypeScript in dev, AND compiles via `holo-build`
 * to a freestanding C11 `COMPONENT_MODULE` + OCI 1.1 image + `B8gPolicy` class.
 */
import type { u32, u64 } from '../interface/stealify-lang/types.mts';

export const POLICY_OK: u32 = 0;
export const POLICY_ERR_DISPLAY: u32 = 1;
export const POLICY_ERR_CAPABILITY: u32 = 4;
export const POLICY_ERR_PERSONA: u32 = 32;

export function policyMeetMask(callerMask: u64, reqMask: u64): u64 {
  return callerMask & reqMask;
}

export function policyAllowsCaps(callerMask: u64, reqMask: u64): u32 {
  if (((callerMask & reqMask) ^ reqMask) === 0) {
    return 1;
  }
  return 0;
}

export function policyAdmissible(
  callerMask: u64,
  reqMask: u64,
  callerDisplay: u32,
  reqDisplay: u32,
  callerPersona: u32,
  reqPersona: u32,
): u32 {
  let violations: u32 = POLICY_OK;
  if (callerDisplay < reqDisplay) {
    violations = violations | POLICY_ERR_DISPLAY;
  }
  if (((callerMask & reqMask) ^ reqMask) !== 0) {
    violations = violations | POLICY_ERR_CAPABILITY;
  }
  if (callerPersona < reqPersona) {
    violations = violations | POLICY_ERR_PERSONA;
  }
  return violations;
}
