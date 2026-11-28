/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * templates/ring-task.mts - Masterpiece Template 2:
 * Lock-Free Mode B Ring Buffer & Zero-Zombie Task Lifecycle.
 *
 * Replaces duplicated ring index & consumer-count logic across
 * `kernel/b8g-abi.h`, `kernel/b8g-kernel.c`, and `sysroot/b8g-si.c`.
 */
import type { u32 } from '../types.mts';

export const TASK_KEEP_LIVE: u32 = 0;
export const TASK_UNLOAD_WIPE: u32 = 1;

export function pendingCount(head: u32, tail: u32): u32 {
  return tail - head;
}

export function canPush(head: u32, tail: u32, capacity: u32): u32 {
  if (pendingCount(head, tail) < capacity) {
    return 1;
  }
  return 0;
}

export function ringIndex(cursor: u32, ringMask: u32): u32 {
  return cursor & ringMask;
}

export function drainLimit(head: u32, tail: u32, maxOps: u32): u32 {
  let pending: u32 = pendingCount(head, tail);
  if (pending < maxOps) {
    return pending;
  }
  return maxOps;
}

export function nextLifecycleAction(consumers: u32): u32 {
  if (consumers <= 1) {
    return TASK_UNLOAD_WIPE;
  }
  return TASK_KEEP_LIVE;
}
