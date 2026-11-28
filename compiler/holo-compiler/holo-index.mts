/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/core/holo-registry/holo-index.mts
 *
 * Pure StealifyLang binary OCI meta-registry (`holo-index.bin`) specification:
 * zero `#include`, zero `#define`, zero C duplication. Compiles directly to
 * Function-Granular OCI 1.1 CAS blobs (Tier-1 x86_64 JIT) or freestanding C11
 * via `holo-build --target=b8g-si`.
 */
import type { u32, u64 } from '../../interface/stealify-lang/types.mts';
import { B8G_VTABLE_MAGIC_V3, B8G_LIFETIME_WARM_RAM } from '../../interface/stealify-lang/constants.mts';

export const HOLO_INDEX_ABI_VERSION: u32 = 3;
export const HOLO_INDEX_HDR_SIZE: u32 = 48;
export const HOLO_INDEX_ENTRY_SIZE: u32 = 96;
export const HOLO_INDEX_MIN_ENTRIES: u32 = 64;
export const HOLO_INDEX_MIN_MANIFEST_BYTES: u32 = 16384;

export interface HoloHeader {
  magic: u64;
  version: u64;
  count: u64;
}

export function initHeader(hdr: HoloHeader, count: u64): u64 {
  hdr.magic = B8G_VTABLE_MAGIC_V3;
  hdr.version = HOLO_INDEX_ABI_VERSION;
  hdr.count = count;
  return hdr.count;
}

export function isValidHeader(hdr: HoloHeader): u32 {
  if (hdr.magic === B8G_VTABLE_MAGIC_V3 && hdr.version === HOLO_INDEX_ABI_VERSION) {
    return 1;
  }
  return 0;
}

export function entryOffset(index: u32): u32 {
  return HOLO_INDEX_HDR_SIZE + (index * HOLO_INDEX_ENTRY_SIZE);
}

export function poolBoundsOk(
  entryCount: u32,
  poolOff: u32,
  poolLen: u32,
  bufLen: u32,
): u32 {
  let entriesEnd: u32 = HOLO_INDEX_HDR_SIZE + (entryCount * HOLO_INDEX_ENTRY_SIZE);
  if (poolOff >= entriesEnd && (poolOff + poolLen) <= bufLen) {
    return 1;
  }
  return 0;
}

export function entryCompare(
  keyA: u64,
  targetA: u32,
  keyB: u64,
  targetB: u32,
): u32 {
  if (keyA < keyB) { return 0; }
  if (keyA > keyB) { return 2; }
  if (targetA < targetB) { return 0; }
  if (targetA > targetB) { return 2; }
  return 1; // exact match
}

export function bsearchMid(lo: u32, hi: u32): u32 {
  return lo + ((hi - lo) >> 1);
}

// Dynamic rule: stamp binary `holo-index.bin` only when scale or sharing justifies it.
export function shouldStampBinaryIndex(
  entryCount: u32,
  manifestBytes: u32,
  lifetime: u32,
): u32 {
  if (entryCount >= HOLO_INDEX_MIN_ENTRIES) { return 1; }
  if (manifestBytes >= HOLO_INDEX_MIN_MANIFEST_BYTES) { return 1; }
  if (lifetime >= B8G_LIFETIME_WARM_RAM) { return 1; }
  return 0;
}
