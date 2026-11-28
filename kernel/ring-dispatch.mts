/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * kernel/ring-dispatch.mts
 *
 * Canonical StealifyLang specification of the B8G Mode B ring buffer geometry,
 * arena header validation, guard verdict mapping, and zero-zombie consumer
 * lifecycle transitions. Imports all constants from `constants.mts` and
 * compiles via `holo-build` into Function-Granular OCI 1.1 blobs (Tier-1 JIT)
 * as well as freestanding C11.
 */
import type { u32 } from '../interface/stealify-lang/types.mts';
import {
  B8G_ARENA_MAGIC_V3,
  B8G_ARENA_VERSION,
  B8G_GATE_ALLOW,
  B8G_GATE_REVOKED,
  B8G_STATUS_OK,
  B8G_STATUS_DENIED,
  B8G_STATUS_REVOKED,
} from '../interface/stealify-lang/constants.mts';

export const TASK_ACTION_KEEP: u32 = 0;
export const TASK_ACTION_UNLOAD_WIPE: u32 = 1;

export function ringPending(head: u32, tail: u32): u32 {
  return tail - head;
}

export function ringIsFull(head: u32, tail: u32, capacity: u32): u32 {
  if ((tail - head) >= capacity) {
    return 1;
  }
  return 0;
}

export function ringSlotIndex(cursor: u32, ringMask: u32): u32 {
  return cursor & ringMask;
}

export function ringCapValid(cap: u32): u32 {
  if (cap !== 0 && (cap & (cap - 1)) === 0) {
    return 1;
  }
  return 0;
}

export function ringCanStep(
  sqHead: u32,
  sqTail: u32,
  cqHead: u32,
  cqTail: u32,
  cap: u32,
): u32 {
  if ((sqTail - sqHead) > 0 && (cqTail - cqHead) < cap) {
    return 1;
  }
  return 0;
}

export function arenaHeaderValid(magic: u32, version: u32): u32 {
  if (magic === B8G_ARENA_MAGIC_V3 && version === B8G_ARENA_VERSION) {
    return 1;
  }
  return 0;
}

export function gateVerdictToStatus(verdict: u32): u32 {
  if (verdict === B8G_GATE_ALLOW) {
    return B8G_STATUS_OK;
  }
  if (verdict === B8G_GATE_REVOKED) {
    return B8G_STATUS_REVOKED;
  }
  return B8G_STATUS_DENIED;
}

export function releaseDecision(consumers: u32): u32 {
  if (consumers <= 1) {
    return TASK_ACTION_UNLOAD_WIPE;
  }
  return TASK_ACTION_KEEP;
}

export function sumDrainBatch(head: u32, tail: u32, maxOps: u32): u32 {
  let pending: u32 = tail - head;
  let drained: u32 = 0;
  for (let i: u32 = 0; i < maxOps && i < pending; i = i + 1) {
    drained = drained + 1;
  }
  return drained;
}
