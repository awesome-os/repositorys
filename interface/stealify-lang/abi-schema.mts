/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/stealify-lang/abi-schema.mts
 *
 * Pure StealifyLang/TS (zero node_modules) declarative schema for canonical
 * B8G binary ABI structs. Single source of truth for:
 *   - `bootstrap-c/include/b8g-abi-types.h` (stamped C11 layout constants)
 *   - Zero-Node TS runtimes importing `ABI_OFFSETS` / `ABI_SIZES` directly
 */

export interface AbiFieldSpec {
  readonly name: string;
  readonly cType: string;
  readonly offset: number;
  readonly size: number;
  readonly count?: number;
}

export interface AbiStructSpec {
  readonly name: string;
  readonly cStructName: string;
  readonly macroPrefix: string;
  readonly align: number;
  readonly size: number;
  readonly sourceHeader: string;
  readonly fields: readonly AbiFieldSpec[];
}

export const ABI_STRUCTS: readonly AbiStructSpec[] = [
  {
    name: 'b8g_vtable_header_t',
    cStructName: 'B8gAbiHeader',
    macroPrefix: 'B8G_VTABLE_HEADER_T',
    align: 8,
    size: 32,
    sourceHeader: 'kernel/b8g-abi.h',
    fields: [
      { name: 'magic',       cType: 'uint32_t', offset: 0,  size: 4 },
      { name: 'abi_version', cType: 'uint32_t', offset: 4,  size: 4 },
      { name: 'struct_size', cType: 'uint32_t', offset: 8,  size: 4 },
      { name: 'flags',       cType: 'uint32_t', offset: 12, size: 4 },
      { name: 'schema_hash', cType: 'uint64_t', offset: 16, size: 8 },
      { name: 'build_id_lo', cType: 'uint64_t', offset: 24, size: 8 },
    ],
  },
  {
    name: 'b8g_task_arena_t',
    cStructName: 'b8g_task_arena',
    macroPrefix: 'B8G_TASK_ARENA_T',
    align: 64,
    size: 64,
    sourceHeader: 'kernel/b8g-abi.h',
    fields: [
      { name: 'magic',       cType: 'uint32_t', offset: 0,  size: 4 },
      { name: 'abi_version', cType: 'uint32_t', offset: 4,  size: 4 },
      { name: 'task_id',     cType: 'uint32_t', offset: 8,  size: 4 },
      { name: 'state',       cType: 'uint32_t', offset: 12, size: 4 },
      { name: 'sq_head',     cType: 'uint32_t', offset: 16, size: 4 },
      { name: 'sq_tail',     cType: 'uint32_t', offset: 20, size: 4 },
      { name: 'cq_head',     cType: 'uint32_t', offset: 24, size: 4 },
      { name: 'cq_tail',     cType: 'uint32_t', offset: 28, size: 4 },
      { name: 'consumers',   cType: 'uint32_t', offset: 32, size: 4 },
      { name: 'generation',  cType: 'uint32_t', offset: 36, size: 4 },
      { name: 'dispatched',  cType: 'uint64_t', offset: 40, size: 8 },
      { name: 'refused',     cType: 'uint64_t', offset: 48, size: 8 },
      { name: 'reserved',    cType: 'uint64_t', offset: 56, size: 8 },
    ],
  },
  {
    name: 'b8g_ring_entry_t',
    cStructName: 'b8g_ring_entry_t',
    macroPrefix: 'B8G_RING_ENTRY_T',
    align: 8,
    size: 64,
    sourceHeader: 'kernel/b8g-abi.h',
    fields: [
      { name: 'opcode',      cType: 'uint16_t', offset: 0,  size: 2 },
      { name: 'flags',       cType: 'uint16_t', offset: 2,  size: 2 },
      { name: 'cap_handle',  cType: 'uint32_t', offset: 4,  size: 4 },
      { name: 'peer_id',     cType: 'uint64_t', offset: 8,  size: 8 },
      { name: 'payload_off', cType: 'uint64_t', offset: 16, size: 8 },
      { name: 'payload_len', cType: 'uint32_t', offset: 24, size: 4 },
      { name: 'status',      cType: 'uint32_t', offset: 28, size: 4 },
      { name: 'seq_id',      cType: 'uint64_t', offset: 32, size: 8 },
      { name: 'deadline_ns', cType: 'uint64_t', offset: 40, size: 8 },
      { name: 'tag',         cType: 'uint64_t', offset: 48, size: 16, count: 2 },
    ],
  },
  {
    name: 'b8g_lattice_t',
    cStructName: 'b8g_lattice',
    macroPrefix: 'B8G_LATTICE_T',
    align: 8,
    size: 32,
    sourceHeader: 'sysroot/src/lattice-axes.h',
    fields: [
      { name: 'boundary',  cType: 'uint8_t',  offset: 0,  size: 1 },
      { name: 'display',   cType: 'uint8_t',  offset: 1,  size: 1 },
      { name: 'lifetime',  cType: 'uint8_t',  offset: 2,  size: 1 },
      { name: 'transport', cType: 'uint8_t',  offset: 3,  size: 1 },
      { name: 'locality',  cType: 'uint8_t',  offset: 4,  size: 1 },
      { name: 'persona',   cType: 'uint8_t',  offset: 5,  size: 1 },
      { name: 'flags',     cType: 'uint8_t',  offset: 6,  size: 1 },
      { name: 'reserved',  cType: 'uint8_t',  offset: 7,  size: 1 },
      { name: 'cap_mask',  cType: 'uint64_t', offset: 8,  size: 8 },
      { name: 'epoch',     cType: 'uint64_t', offset: 16, size: 8 },
      { name: 'tenant_id', cType: 'uint64_t', offset: 24, size: 8 },
    ],
  },
  {
    name: 'b8g_slab_hdr_t',
    cStructName: 'b8g_slab_hdr_t',
    macroPrefix: 'B8G_SLAB_HDR_T',
    align: 8,
    size: 48,
    sourceHeader: 'compiler/b8g-build/src/oci/oci-volume.h',
    fields: [
      { name: 'magic',       cType: 'uint64_t', offset: 0,  size: 8 },
      { name: 'version',     cType: 'uint64_t', offset: 8,  size: 8 },
      { name: 'count',       cType: 'uint64_t', offset: 16, size: 8 },
      { name: 'total_bytes', cType: 'uint64_t', offset: 24, size: 8 },
      { name: 'reserved',    cType: 'uint64_t', offset: 32, size: 16, count: 2 },
    ],
  },
  {
    name: 'b8g_slab_entry_t',
    cStructName: 'b8g_slab_entry_t',
    macroPrefix: 'B8G_SLAB_ENTRY_T',
    align: 8,
    size: 64,
    sourceHeader: 'compiler/b8g-build/src/oci/oci-volume.h',
    fields: [
      { name: 'key_hash64', cType: 'uint64_t', offset: 0,  size: 8 },
      { name: 'blob_off',   cType: 'uint64_t', offset: 8,  size: 8 },
      { name: 'blob_len',   cType: 'uint64_t', offset: 16, size: 8 },
      { name: 'name',       cType: 'char',     offset: 24, size: 39, count: 39 },
      { name: 'kind',       cType: 'uint8_t',  offset: 63, size: 1 },
    ],
  },
] as const;

/* Self-verify contiguous, non-overlapping layout proofs at import time. */
for (const s of ABI_STRUCTS) {
  let cursor = 0;
  for (const f of s.fields) {
    if (f.offset !== cursor) {
      throw new Error(
        `ABI layout mismatch in ${s.name}.${f.name}: expected offset ${cursor}, got ${f.offset}`,
      );
    }
    cursor += f.size;
  }
  if (cursor !== s.size) {
    throw new Error(
      `ABI size mismatch in ${s.name}: fields sum to ${cursor}, declared size ${s.size}`,
    );
  }
}

export const ABI_OFFSETS: Readonly<Record<string, Readonly<Record<string, number>>>> =
  Object.freeze(
    Object.fromEntries(
      ABI_STRUCTS.map((s) => [
        s.name,
        Object.freeze(
          Object.fromEntries(s.fields.map((f) => [f.name, f.offset])),
        ),
      ]),
    ),
  );

export const ABI_SIZES: Readonly<Record<string, number>> = Object.freeze(
  Object.fromEntries(ABI_STRUCTS.map((s) => [s.name, s.size])),
);
