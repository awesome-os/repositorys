/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * compiler/holo-compiler/holo-gate.mts
 *
 * Stage-2 StealifyLang self-hosted decision logic for `holo-compiler`:
 *   1. Artifact classification: Volume (no policy) vs Runnable Container vs Checkpoint
 *   2. 3-Gate rolling rebuild planner (ABI -> AST -> Impl)
 *   3. Constant-time capability guard verdict (ALLOW / DENY / REVOKED)
 */
import type { u32, u64 } from '../../interface/stealify-lang/types.mts';

export const ARTIFACT_VOLUME: u32 = 0;
export const ARTIFACT_CONTAINER: u32 = 1;
export const ARTIFACT_CHECKPOINT: u32 = 2;

export const GATE_SKIP: u32 = 0;
export const GATE_REBUILD_IMPL: u32 = 1;
export const GATE_REBUILD_DOWNSTREAM: u32 = 2;

export const VERDICT_ALLOW: u32 = 0;
export const VERDICT_DENY: u32 = 1;
export const VERDICT_REVOKED: u32 = 2;

function hasBit(flags: u32, bit: u32): u32 {
  if ((flags & bit) !== 0) {
    return 1;
  }
  return 0;
}

export function classifyArtifact(flags: u32): u32 {
  /* bit 0 = hasPolicy, bit 1 = hasInterface, bit 2 = hasCheckpoint */
  if (hasBit(flags, 1) === 0) {
    return ARTIFACT_VOLUME;
  }
  if (hasBit(flags, 4) !== 0) {
    return ARTIFACT_CHECKPOINT;
  }
  if (hasBit(flags, 2) !== 0) {
    return ARTIFACT_CONTAINER;
  }
  return ARTIFACT_VOLUME;
}

export function gateRebuildPlan(
  oldAbi: u64,
  newAbi: u64,
  oldAst: u64,
  newAst: u64,
  oldImpl: u64,
  newImpl: u64,
): u32 {
  if (oldAbi !== newAbi) {
    return GATE_REBUILD_DOWNSTREAM;
  }
  if (oldAst !== newAst || oldImpl !== newImpl) {
    return GATE_REBUILD_IMPL;
  }
  return GATE_SKIP;
}

export function guardVerdict(
  effectiveMask: u64,
  requiredMask: u64,
  lock: u64,
  revokedLock: u64,
): u32 {
  if (lock !== 0 && lock === revokedLock) {
    return VERDICT_REVOKED;
  }
  if (((effectiveMask & requiredMask) ^ requiredMask) === 0) {
    return VERDICT_ALLOW;
  }
  return VERDICT_DENY;
}
