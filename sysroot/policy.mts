/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * sysroot/policy.mts - Stage-1 StealifyLang rewrite of the B8G Policy Gate.
 *
 * Imports canonical constants directly from `constants.mts` (Rollup-style
 * AST tree-shaking drops all 66 unused constants automatically!).
 */
import type { u32, u64 } from '../interface/stealify-lang/types.mts';
import {
  B8G_POLICY_OK,
  B8G_POLICY_ERR_DISPLAY,
  B8G_POLICY_ERR_CAPABILITY,
  B8G_POLICY_ERR_PERSONA,
} from '../interface/stealify-lang/constants.mts';

export function policyMeetMask(callerMask: u64, reqMask: u64): u64 {
  return callerMask & reqMask;
}

export function policyAllowsCaps(callerMask: u64, reqMask: u64): u32 {
  if (((callerMask & reqMask) ^ reqMask) === 0) {
    return 1;
  }
  return 0;
}

export function main(caps: u64): u32 {
  if (((caps & 1) ^ 1) === 0) {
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
  let violations: u32 = B8G_POLICY_OK;
  if (callerDisplay < reqDisplay) {
    violations = violations | B8G_POLICY_ERR_DISPLAY;
  }
  if (((callerMask & reqMask) ^ reqMask) !== 0) {
    violations = violations | B8G_POLICY_ERR_CAPABILITY;
  }
  if (callerPersona < reqPersona) {
    violations = violations | B8G_POLICY_ERR_PERSONA;
  }
  return violations;
}
