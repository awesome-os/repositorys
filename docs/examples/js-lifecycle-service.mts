// SPDX-License-Identifier: BSD-3-Clause
//
// docs/examples/js-lifecycle-service.mts
//
// Zero-@ StealifyLang container lifecycle service.
// - Container traits are plain `export const` values from `constants.mts`.
// - Lifecycle hooks (`init`, `readiness`, `preStop`, `dispose`) are plain
//   `export function` blobs — zero decorators, zero classes, 100% erasable TS.
// - `b8g-run` automatically executes `init -> readiness -> <method> -> preStop -> dispose`.

import type { u32, u64 } from '../../interface/stealify-lang/types.mts';
import {
  B8G_LIFETIME_WARM_RAM,
  B8G_LOCALITY_LOCAL_RAM,
  B8G_DISPLAY_HEADLESS,
  B8G_PERSONA_CONSUMER,
  B8G_SI_CAP_CAS_READ,
} from '../../interface/stealify-lang/constants.mts';

// Stamped directly into OCI 1.1 manifest.json lattice annotations by b8g-build
export const CONTAINER_LIFETIME: u32 = B8G_LIFETIME_WARM_RAM;
export const CONTAINER_LOCALITY: u32 = B8G_LOCALITY_LOCAL_RAM;
export const CONTAINER_DISPLAY: u32 = B8G_DISPLAY_HEADLESS;
export const CONTAINER_PERSONA: u32 = B8G_PERSONA_CONSUMER;

export function init(): u32 {
  return 1;
}

export function readiness(caps: u64): u32 {
  if (((caps & B8G_SI_CAP_CAS_READ) ^ B8G_SI_CAP_CAS_READ) === 0) {
    return 1;
  }
  return 0;
}

export function handleRequest(a: u64, b: u64): u64 {
  return (a * 3) + b;
}

export function main(caps: u64): u64 {
  if (((caps & B8G_SI_CAP_CAS_READ) ^ B8G_SI_CAP_CAS_READ) === 0) {
    return 42;
  }
  return 0;
}

export function preStop(): u32 {
  return 0;
}

export function dispose(): u32 {
  return 0;
}
