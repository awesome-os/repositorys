/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * compiler/holo-compiler/oci-policy.mts
 *
 * Pure, auditable StealifyLang OCI container admission policy rules
 * corresponding to `src/oci/oci-run.h`:
 *   1. Display rank gate (`hostDisplay >= reqDisplay`)
 *   2. Data locality gate (private data cannot cross outward beyond host zone)
 *   3. Persona plane gate (`hostPersona >= reqPersona`)
 *   4. Transport gate (B8G016: local HTTP IPC strictly forbidden)
 *   5. Runnable container admission (passive Volumes without policy fail closed)
 */
import type { u32, u64 } from '../../interface/stealify-lang/types.mts';
import { B8G_TRANSPORT_HTTP_LOCAL } from '../../interface/stealify-lang/constants.mts';

export function ociDisplayRankOk(hostDisplay: u32, reqDisplay: u32): u32 {
  if (hostDisplay >= reqDisplay) {
    return 1;
  }
  return 0;
}

export function ociLocalityOk(
  hostLocality: u32,
  reqLocality: u32,
  isPrivate: u32,
): u32 {
  if (isPrivate !== 0 && reqLocality > hostLocality) {
    return 0;
  }
  return 1;
}

export function ociPersonaOk(hostPersona: u32, reqPersona: u32): u32 {
  if (hostPersona >= reqPersona) {
    return 1;
  }
  return 0;
}

export function ociTransportAllowed(transport: u32): u32 {
  if (transport === B8G_TRANSPORT_HTTP_LOCAL) {
    return 0;
  }
  return 1;
}

export function ociContainerRunnable(
  hasPolicy: u32,
  hostCaps: u64,
  reqCaps: u64,
  transport: u32,
): u32 {
  if (hasPolicy === 0) {
    return 0;
  }
  if (transport === B8G_TRANSPORT_HTTP_LOCAL) {
    return 0;
  }
  if (((hostCaps & reqCaps) ^ reqCaps) === 0) {
    return 1;
  }
  return 0;
}
