/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * holo-index.h - Zero-parse binary index ("Registry of OCI Registries").
 *
 * Pre-compiled from Git-tracked OCI manifests into a single 64-bit aligned
 * binary blob prefixed by `B8gAbiHeader`. Consumers mmap it and run O(log N)
 * lookups with zero JSON parsing and zero heap allocation.
 */
#ifndef B8G_INTERFACE_HOLO_INDEX_H
#define B8G_INTERFACE_HOLO_INDEX_H

#include "b8g-abi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HOLO_INDEX_ABI_VERSION 3u
#define HOLO_INDEX_SCHEMA_HASH 0x484F4C4F49445833ULL /* "HOLOIDX3" */

/* 48-byte binary index header (starts with 32-byte B8gAbiHeader). */
typedef struct holo_index_hdr {
  B8gAbiHeader header;
  uint32_t entry_count;
  uint32_t string_pool_off;
  uint32_t string_pool_len;
  uint32_t reserved;
} holo_index_hdr_t;

/* 96-byte fixed-width sorted index record. */
typedef struct holo_index_entry {
  uint64_t key_hash64; /* FNV-1a 64-bit hash of package ref name     */
  uint32_t target_id;  /* target triple ordinal (0 = any/universal)  */
  uint32_t mirror_off; /* byte offset inside string pool             */
  uint32_t mirror_len; /* byte length of primary OCI mirror URL      */
  uint32_t flags;      /* reserved                                   */
  uint64_t blob_size;  /* artifact/blob size in bytes                */
  uint8_t sha512[64];  /* raw 64-byte SHA-512 content digest         */
} holo_index_entry_t;

B8G_STATIC_ASSERT(sizeof(holo_index_hdr_t) == 48u, "holo_index_hdr_t must be 48 bytes");
B8G_STATIC_ASSERT(offsetof(holo_index_hdr_t, header) == 0u, "holo_index_hdr_t starts with B8gAbiHeader");
B8G_STATIC_ASSERT(sizeof(holo_index_entry_t) == 96u, "holo_index_entry_t must be 96 bytes");

/* Deterministic FNV-1a 64-bit key hash. */
static inline uint64_t holo_index_hash_key(const char *name, size_t len) {
  uint64_t h = 14695981039346656037ULL;
  for (size_t i = 0u; i < len; ++i) {
    h ^= (uint64_t)(uint8_t)name[i];
    h *= 1099511628211ULL;
  }
  return h;
}

typedef struct holo_index_item_in {
  const char *name;
  size_t name_len;
  uint32_t target_id;
  uint64_t blob_size;
  const uint8_t *sha512; /* 64 bytes */
  const char *mirror_url;
  size_t mirror_len;
} holo_index_item_in_t;

/* Serializes items into a sorted zero-parse binary index inside `out_buf`.
 * Returns total bytes written, or 0 on error / insufficient capacity. */
size_t holo_index_build(const holo_index_item_in_t *items, uint32_t count,
                        uint8_t *out_buf, size_t out_cap);

/* Validates B8gAbiHeader + bounds of an mmap'd or RAM binary index. */
bool holo_index_validate(const uint8_t *buf, size_t buf_len);

/* O(log N) zero-allocation lookup by (name, target_id). Returns pointer inside
 * `buf` (and optionally mirror URL slice), or NULL if not found. */
const holo_index_entry_t *holo_index_lookup(const uint8_t *buf, size_t buf_len,
                                            const char *name, size_t name_len,
                                            uint32_t target_id,
                                            const char **out_mirror,
                                            size_t *out_mirror_len);

#ifdef __cplusplus
}
#endif

#endif /* B8G_INTERFACE_HOLO_INDEX_H */
