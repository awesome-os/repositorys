/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/core/holo-registry/holo-index.mts
 *
 * Zero-`#include`, zero-`#define`, erasable StealifyLang `.mts` binary OCI
 * header validator & counter. The `HoloHeader` interface lowers to
 * hardware-tagged capability memory (`B8G_OP_CLD` / `B8G_OP_CST`), and
 * constants fit cleanly in 14-bit `MOVI` immediates (`0..16383`) on `b8g-b8g`.
 */
import type { u32, u64 } from '../../stealify-lang/types.mts';

export const HOLO_INDEX_MAGIC: u64 = 8191;
export const HOLO_INDEX_VERSION: u64 = 3;

export interface HoloHeader {
  magic: u64;
  version: u64;
  count: u64;
}

export function initHeader(hdr: HoloHeader, count: u64): u64 {
  hdr.magic = HOLO_INDEX_MAGIC;
  hdr.version = HOLO_INDEX_VERSION;
  hdr.count = count;
  return hdr.count;
}

export function isValidHeader(hdr: HoloHeader): u32 {
  if (hdr.magic === HOLO_INDEX_MAGIC && hdr.version === HOLO_INDEX_VERSION) {
    return 1;
  }
  return 0;
}

export function bumpCount(hdr: HoloHeader, delta: u64): u64 {
  hdr.count = hdr.count + delta;
  return hdr.count;
}
