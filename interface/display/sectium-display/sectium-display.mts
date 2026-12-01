/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/display/sectium-display/sectium-display.mts
 *
 * Pure StealifyLang end-to-end definition for `sectium-display` (formerly
 * `chromium-baseline`): a VMM-like host-to-display link & resource-sharing
 * boundary layered as Tier 2 of `interface/display/`.
 *
 * Compiles directly to bare-metal `b8g-b8g` (`.b8g`, 0 C, 0 LLVM) AND runs
 * directly in Node.js ESM with 100% parity.
 */
import type { u32, u64 } from '../../stealify-lang/types.mts';
import {
  B8G_DISPLAY_HEADLESS,
  B8G_LIFETIME_WARM_RAM,
  B8G_LOCALITY_LOCAL_RAM,
  B8G_PERSONA_CONSUMER,
  B8G_SI_CAP_CAS_READ,
  B8G_SI_CAP_STREAM_PUSH,
} from '../../stealify-lang/constants.mts';

export const CONTAINER_LIFETIME: u32 = B8G_LIFETIME_WARM_RAM;
export const CONTAINER_LOCALITY: u32 = B8G_LOCALITY_LOCAL_RAM;
export const CONTAINER_DISPLAY: u32 = B8G_DISPLAY_HEADLESS;
export const CONTAINER_PERSONA: u32 = B8G_PERSONA_CONSUMER;

/* Dual-channel isolation: command (control/leases) vs display (pure visual art) */
export const SECTIUM_CH_COMMAND: u32 = 1;
export const SECTIUM_CH_DISPLAY: u32 = 2;

/* 3-bit wake & resource-sharing leases */
export const LEASE_NONE: u32 = 0;
export const LEASE_AUDIO: u32 = 1;
export const LEASE_NET_PUSH: u32 = 2;
export const LEASE_COMPUTE: u32 = 4;
export const LEASE_ALL_MASK: u32 = 7;

/* Constant-time lease gate: returns 1 iff `granted` covers `required` */
export function leaseAllows(granted: u32, required: u32): u32 {
  if (((granted & required) ^ required) === 0) {
    return 1;
  }
  return 0;
}

/* Channel isolation check: opKind 0=damage/rebind (display), 1=lease/actor (command) */
export function channelAdmitsOp(channel: u32, opKind: u32): u32 {
  if (channel === 2) {
    if (opKind === 0) {
      return 1;
    }
  }
  if (channel === 1) {
    if (opKind === 1) {
      return 1;
    }
  }
  return 0;
}

/* Validate a surface damage rect fits inside (fbWidth x fbHeight) */
export function damageRectValid(x: u32, y: u32, w: u32, h: u32, fbW: u32, fbH: u32): u32 {
  if (w === 0) {
    return 0;
  }
  if (h === 0) {
    return 0;
  }
  if ((x + w) > fbW) {
    return 0;
  }
  if ((y + h) > fbH) {
    return 0;
  }
  return 1;
}

/* Compute 64-byte-aligned shared arena byte offset for a surface slot */
export function surfaceArenaOffset(slotIdx: u32, strideBytes: u64): u64 {
  return slotIdx * strideBytes;
}

/* Standard B8G zero-@ container lifecycle hooks */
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
    b8gPrint("[sectium-display] ready (host-to-display VMM resource link)\n");
    return 2;
  }
  return 0;
}

export function preStop(): u32 {
  return 0;
}

export function dispose(): u32 {
  return 0;
}
