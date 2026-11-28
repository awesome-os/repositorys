/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * kernel/ring-dispatch.mts
 *
 * Stage-2 StealifyLang specification of the B8G Mode B ring buffer geometry
 * and zero-zombie consumer lifecycle transitions. Compiles via `holo-build`
 * to a freestanding C11 OCI 1.1 container + `RingDispatch` JS/TS class.
 */
import type { u32 } from '../interface/stealify-lang/types.mts';

export const TASK_STATE_UNUSED: u32 = 0;
export const TASK_STATE_LIVE: u32 = 1;
export const TASK_ACTION_KEEP: u32 = 0;
export const TASK_ACTION_UNLOAD_WIPE: u32 = 1;

export function ringPending(head: u32, tail: u32): u32 {
  return tail - head;
}

export function ringIsFull(head: u32, tail: u32, capacity: u32): u32 {
  if (ringPending(head, tail) >= capacity) {
    return 1;
  }
  return 0;
}

export function ringSlotIndex(cursor: u32, ringMask: u32): u32 {
  return cursor & ringMask;
}

export function releaseDecision(consumers: u32): u32 {
  if (consumers <= 1) {
    return TASK_ACTION_UNLOAD_WIPE;
  }
  return TASK_ACTION_KEEP;
}

export function sumDrainBatch(head: u32, tail: u32, maxOps: u32): u32 {
  let pending: u32 = ringPending(head, tail);
  let drained: u32 = 0;
  for (let i: u32 = 0; i < maxOps && i < pending; i = i + 1) {
    drained = drained + 1;
  }
  return drained;
}
