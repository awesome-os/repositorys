/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/display/sectium-display/sectium-display.mts
 *
 * Pure StealifyLang end-to-end definition for `b8g/display/sectium`:
 * Universal 6-tier Meta-Display & Host-to-Display VMM Resource Link.
 *
 * Progressive display ladder (all over one B8G_SI_OP_STREAM_PUSH/PULL contract):
 *   0 = VT100       (80x25 serial / UEFI GOP console)
 *   1 = VT220       (CSI/SGR regions & DEC line drawing)
 *   2 = ANSI256     (256-color / 24-bit truecolor half-block)
 *   3 = KITTY       (Kitty Graphics f=32/f=100 + Kitty Keyboard CSI >5u)
 *   4 = SKIA_2D     (Hardware 2D Skia / Blink surface via b8g/display/sectium)
 *   5 = VMM_VIRTIO  (Direct VirtIO-GPU 2D/Venus Vulkan + virtio-input)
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

/* Universal Meta-Display Tiers */
export const MODE_VT100: u32 = 0;
export const MODE_VT220: u32 = 1;
export const MODE_ANSI256: u32 = 2;
export const MODE_KITTY: u32 = 3;
export const MODE_SKIA_2D: u32 = 4;
export const MODE_VMM_VIRTIO: u32 = 5;

/* Input return-path kinds on channel: 'command' (STREAM_PULL) */
export const INPUT_TTY_BYTES: u32 = 0;  /* VT100 / VT220 / ANSI256 */
export const INPUT_KITTY_KKP: u32 = 1;  /* Kitty CSI u protocol */
export const INPUT_POINTER_DOM: u32 = 2;/* Skia 2D / Sectium surface */
export const INPUT_VIRTIO_EVDEV: u32 = 3;/* VMM virtio-input / evdev */

/* Dual-channel isolation & 3-bit wake leases */
export const SECTIUM_CH_COMMAND: u32 = 1;
export const SECTIUM_CH_DISPLAY: u32 = 2;
export const LEASE_AUDIO: u32 = 1;
export const LEASE_NET_PUSH: u32 = 2;
export const LEASE_COMPUTE: u32 = 4;

/* Deterministic fallback negotiation: clamps requested mode to host capability ceiling */
export function negotiateDisplayMode(requested: u32, hostMaxMode: u32): u32 {
  if (requested > 5) {
    return hostMaxMode;
  }
  if (requested > hostMaxMode) {
    return hostMaxMode;
  }
  return requested;
}

/* Map active display mode to its canonical bi-directional input protocol */
export function displayInputKind(mode: u32): u32 {
  if (mode === 5) {
    return 3; /* virtio-input evdev */
  }
  if (mode === 4) {
    return 2; /* Skia / pointer DOM */
  }
  if (mode === 3) {
    return 1; /* Kitty KKP */
  }
  return 0; /* TTY bytes */
}

/* Reflect full progressive capability bitmask for a negotiated mode (replaces terminfo DB):
 * bit0=VT100, bit1=VT220, bit2=256COLOR/TRUECOLOR, bit3=KITTY_GFX+KKP, bit4=SKIA_2D, bit5=VIRTIO_GPU */
export function displayCapMask(mode: u32): u32 {
  if (mode >= 5) { return 63; } /* 0b111111 */
  if (mode === 4) { return 31; } /* 0b011111 */
  if (mode === 3) { return 15; } /* 0b001111 */
  if (mode === 2) { return 7; }  /* 0b000111 */
  if (mode === 1) { return 3; }  /* 0b000011 */
  return 1;                      /* 0b000001 */
}

/* Constant-time lease gate: returns 1 iff `granted` covers `required` */
export function leaseAllows(granted: u32, required: u32): u32 {
  if (((granted & required) ^ required) === 0) {
    return 1;
  }
  return 0;
}

/* Channel isolation check: opKind 0=damage/rebind (display), 1=lease/mode/input (command) */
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
  if (w === 0) { return 0; }
  if (h === 0) { return 0; }
  if ((x + w) > fbW) { return 0; }
  if ((y + h) > fbH) { return 0; }
  return 1;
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
    b8gPrint("[b8g/display/sectium] universal 6-tier meta-display ready (VT100..VMM-VirtIO)\n");
    return 6;
  }
  return 0;
}

export function preStop(): u32 {
  return 0;
}

export function dispose(): u32 {
  return 0;
}
