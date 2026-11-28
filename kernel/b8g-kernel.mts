/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * kernel/b8g-kernel.mts
 *
 * Canonical StealifyLang specification of the B8G microkernel's core invariants,
 * 1-to-1 with `kernel/b8g-kernel.c` and `kernel/b8g-kernel.h`.
 *
 * Pure, auditable, zero-decorator StealifyLang: imports typed constants from
 * `interface/stealify-lang/constants.mts` and erasable scalar types from
 * `interface/stealify-lang/types.mts`. Runs directly in JS/Node and compiles
 * via `holo-build` into `b8g-b8g` OCI 1.1 artifacts.
 */
import type { u32, u64 } from '../interface/stealify-lang/types.mts';
import {
  B8G_VTABLE_MAGIC_V3,
  B8G_GUARD_ABI_VERSION,
  B8G_VTABLE_HEADER_SIZE,
  COMPONENT_MODULE_MAGIC,
} from '../interface/stealify-lang/constants.mts';

/** Returns 1 if `taskId < maxTasks`, else 0. */
export function kernelTaskIdValid(taskId: u32, maxTasks: u32): u32 {
  if (taskId < maxTasks) {
    return 1;
  }
  return 0;
}

/** Returns 1 if `slotIdx !== 0 && slotIdx < maxCaps`, else 0 (slot 0 is null). */
export function kernelCapSlotValid(slotIdx: u32, maxCaps: u32): u32 {
  if (slotIdx !== 0 && slotIdx < maxCaps) {
    return 1;
  }
  return 0;
}

/** Round-robin task cursor advance: wraps to 0 when `(idx + 1) >= maxTasks`. */
export function kernelNextCursor(idx: u32, maxTasks: u32): u32 {
  let next: u32 = idx + 1;
  if (next >= maxTasks) {
    return 0;
  }
  return next;
}

/** Validates guard vtable header magic, ABI version, and struct size bounds. */
export function kernelGuardHeaderOk(
  magic: u32,
  abiVer: u32,
  structSize: u32,
  minSize: u32,
): u32 {
  if (
    magic === B8G_VTABLE_MAGIC_V3 &&
    abiVer >= B8G_GUARD_ABI_VERSION &&
    structSize >= minSize &&
    structSize >= B8G_VTABLE_HEADER_SIZE
  ) {
    return 1;
  }
  return 0;
}

/** Validates component module descriptor magic and version range `[1, hostVer]`. */
export function kernelDescriptorOk(
  magic: u32,
  descVer: u32,
  hostVer: u32,
): u32 {
  if (
    magic === COMPONENT_MODULE_MAGIC &&
    descVer >= 1 &&
    descVer <= hostVer
  ) {
    return 1;
  }
  return 0;
}

/** Effective initial consumer count: 0 defaults to 1 to prevent instant unload. */
export function kernelEffectiveConsumers(requested: u32): u32 {
  if (requested === 0) {
    return 1;
  }
  return requested;
}

/** Validates declarative materialization cap count against table and output bounds. */
export function kernelMaterializeCountOk(
  capCount: u32,
  maxCaps: u32,
  outSlotsLen: u32,
): u32 {
  if (capCount < maxCaps && outSlotsLen >= capCount) {
    return 1;
  }
  return 0;
}
