/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * templates/abi-negotiator.mts - Masterpiece Template 3:
 * Append-Only `B8gAbiHeader` v3 & `'LOAB'` Descriptor Negotiation.
 *
 * Replaces repeated magic/version/size/schema_hash checks across
 * `kernel/b8g-abi.h`, `kernel/b8g-abi.hpp`, `b8g-abi-node.c`, and `oci-run.h`.
 */
import type { u32, u64 } from '../types.mts';

export const B8G_VTABLE_MAGIC_V3: u32 = 1110984499; /* 0x42384733 'B8G3' */
export const B8G_VTABLE_HEADER_SIZE: u32 = 32;
export const COMPONENT_MODULE_MAGIC: u32 = 1280262466; /* 0x4C4F4142 'LOAB' */

export function vtableCompatible(
  magic: u32,
  abiVersion: u32,
  structSize: u32,
  schemaHash: u64,
  minVersion: u32,
  requiredSize: u32,
  expectedSchemaHash: u64,
): u32 {
  if (magic !== B8G_VTABLE_MAGIC_V3) {
    return 0;
  }
  if (abiVersion < minVersion) {
    return 0;
  }
  if (structSize < requiredSize || structSize < B8G_VTABLE_HEADER_SIZE) {
    return 0;
  }
  if (expectedSchemaHash !== 0 && schemaHash !== expectedSchemaHash) {
    return 0;
  }
  return 1;
}

export function descriptorCompatible(
  magic: u32,
  componentVersion: u32,
  hostVersion: u32,
): u32 {
  if (magic !== COMPONENT_MODULE_MAGIC) {
    return 0;
  }
  if (componentVersion < 1 || componentVersion > hostVersion) {
    return 0;
  }
  return 1;
}
