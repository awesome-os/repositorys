// SPDX-License-Identifier: BSD-3-Clause
//
// docs/examples/js-b8g-print.mts
//
// Native StealifyLang `.b8g` container demonstrating `b8gPrint("...")` string
// output over Mode-B `B8G_SI_OP_STREAM_PUSH` (`c[0]` task arena + `B8G_OP_KICK`).

import type { u32, u64 } from '../../interface/stealify-lang/types.mts';
import {
  B8G_LIFETIME_WARM_RAM,
  B8G_LOCALITY_LOCAL_RAM,
  B8G_DISPLAY_HEADLESS,
  B8G_PERSONA_CONSUMER,
  B8G_SI_CAP_CAS_READ,
  B8G_SI_CAP_STREAM_PUSH,
} from '../../interface/stealify-lang/constants.mts';

export const CONTAINER_LIFETIME: u32 = B8G_LIFETIME_WARM_RAM;
export const CONTAINER_LOCALITY: u32 = B8G_LOCALITY_LOCAL_RAM;
export const CONTAINER_DISPLAY: u32 = B8G_DISPLAY_HEADLESS;
export const CONTAINER_PERSONA: u32 = B8G_PERSONA_CONSUMER;

export function init(): u32 {
  return 1;
}

export function readiness(caps: u64): u32 {
  if (((caps & (B8G_SI_CAP_CAS_READ | B8G_SI_CAP_STREAM_PUSH)) ^ (B8G_SI_CAP_CAS_READ | B8G_SI_CAP_STREAM_PUSH)) === 0) {
    return 1;
  }
  return 0;
}

export function main(caps: u64): u64 {
  if (((caps & B8G_SI_CAP_STREAM_PUSH) ^ B8G_SI_CAP_STREAM_PUSH) === 0) {
    b8gPrint("\x1b[38;2;46;204;113m[stealify] Hello from native .b8g (VT100/GOP)!\x1b[0m\n");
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
