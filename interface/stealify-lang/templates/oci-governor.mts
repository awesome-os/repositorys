/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * templates/oci-governor.mts - Masterpiece Template 4:
 * OCI 1.1 Volume vs. Container Classifier & 3-Gate Rolling Rebuild Planner.
 *
 * Replaces duplicated manifest/gate logic across `holo-compiler.c`,
 * `src/oci-build.h`, and `src/oci-run.h`.
 */
import type { u32, u64 } from '../types.mts';

export const KIND_VOLUME: u32 = 0;
export const KIND_CONTAINER: u32 = 1;
export const KIND_CHECKPOINT: u32 = 2;

export const REBUILD_NONE: u32 = 0;
export const REBUILD_SELF: u32 = 1;
export const REBUILD_ALL_DOWNSTREAM: u32 = 2;

export function classifyOciArtifact(
  hasPolicy: u32,
  hasInterface: u32,
  hasCheckpoint: u32,
): u32 {
  if (hasPolicy === 0) {
    return KIND_VOLUME;
  }
  if (hasCheckpoint !== 0) {
    return KIND_CHECKPOINT;
  }
  if (hasInterface !== 0) {
    return KIND_CONTAINER;
  }
  return KIND_VOLUME;
}

export function planRollingRebuild(
  oldAbi: u64,
  newAbi: u64,
  oldAst: u64,
  newAst: u64,
  oldImpl: u64,
  newImpl: u64,
): u32 {
  if (oldAbi !== newAbi) {
    return REBUILD_ALL_DOWNSTREAM;
  }
  if (oldAst !== newAst || oldImpl !== newImpl) {
    return REBUILD_SELF;
  }
  return REBUILD_NONE;
}
