/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * holo-index.c - Freestanding C11 builder & O(log N) reader for holo-index.bin.
 */
#include "holo-index.h"

static void idx_copy(uint8_t *dst, const uint8_t *src, size_t n) {
  for (size_t i = 0u; i < n; ++i) dst[i] = src[i];
}

static bool entry_less(const holo_index_entry_t *a, const holo_index_entry_t *b) {
  if (a->key_hash64 != b->key_hash64) return a->key_hash64 < b->key_hash64;
  return a->target_id < b->target_id;
}

size_t holo_index_build(const holo_index_item_in_t *items, uint32_t count,
                        uint8_t *out_buf, size_t out_cap) {
  if (out_buf == NULL || (count > 0u && items == NULL)) return 0u;
  size_t entries_bytes = (size_t)count * sizeof(holo_index_entry_t);
  size_t pool_off = sizeof(holo_index_hdr_t) + entries_bytes;
  size_t pool_len = 0u;
  for (uint32_t i = 0u; i < count; ++i) {
    if (items[i].name == NULL || items[i].sha512 == NULL ||
        (items[i].mirror_len > 0u && items[i].mirror_url == NULL)) {
      return 0u;
    }
    pool_len += items[i].mirror_len;
  }
  size_t total = pool_off + pool_len;
  if (total > out_cap) return 0u;

  holo_index_hdr_t *hdr = (holo_index_hdr_t *)out_buf;
  b8g_vtable_header_init(&hdr->header, HOLO_INDEX_ABI_VERSION,
                         (uint32_t)sizeof(holo_index_hdr_t), 0u,
                         HOLO_INDEX_SCHEMA_HASH, 0u);
  hdr->entry_count = count;
  hdr->string_pool_off = (uint32_t)pool_off;
  hdr->string_pool_len = (uint32_t)pool_len;
  hdr->reserved = 0u;

  holo_index_entry_t *entries = (holo_index_entry_t *)(out_buf + sizeof(holo_index_hdr_t));
  uint8_t *pool = out_buf + pool_off;
  uint32_t cur_off = 0u;

  for (uint32_t i = 0u; i < count; ++i) {
    entries[i].key_hash64 = holo_index_hash_key(items[i].name, items[i].name_len);
    entries[i].target_id = items[i].target_id;
    entries[i].mirror_off = cur_off;
    entries[i].mirror_len = (uint32_t)items[i].mirror_len;
    entries[i].flags = 0u;
    entries[i].blob_size = items[i].blob_size;
    idx_copy(entries[i].sha512, items[i].sha512, 64u);
    idx_copy(pool + cur_off, (const uint8_t *)items[i].mirror_url, items[i].mirror_len);
    cur_off += (uint32_t)items[i].mirror_len;
  }

  /* Insertion sort in place (freestanding, zero qsort/stdlib dependency). */
  for (uint32_t i = 1u; i < count; ++i) {
    holo_index_entry_t key = entries[i];
    uint32_t j = i;
    while (j > 0u && entry_less(&key, &entries[j - 1u])) {
      entries[j] = entries[j - 1u];
      --j;
    }
    entries[j] = key;
  }
  return total;
}

bool holo_index_validate(const uint8_t *buf, size_t buf_len) {
  if (buf == NULL || buf_len < sizeof(holo_index_hdr_t)) return false;
  const holo_index_hdr_t *hdr = (const holo_index_hdr_t *)buf;
  if (!b8g_vtable_is_compatible(&hdr->header, HOLO_INDEX_ABI_VERSION,
                                (uint32_t)sizeof(holo_index_hdr_t),
                                HOLO_INDEX_SCHEMA_HASH)) {
    return false;
  }
  size_t entries_end = sizeof(holo_index_hdr_t) + (size_t)hdr->entry_count * sizeof(holo_index_entry_t);
  if (hdr->string_pool_off < entries_end) return false;
  if ((size_t)hdr->string_pool_off + (size_t)hdr->string_pool_len > buf_len) return false;
  return true;
}

const holo_index_entry_t *holo_index_lookup(const uint8_t *buf, size_t buf_len,
                                            const char *name, size_t name_len,
                                            uint32_t target_id,
                                            const char **out_mirror,
                                            size_t *out_mirror_len) {
  if (!holo_index_validate(buf, buf_len) || name == NULL) return NULL;
  const holo_index_hdr_t *hdr = (const holo_index_hdr_t *)buf;
  const holo_index_entry_t *entries = (const holo_index_entry_t *)(buf + sizeof(holo_index_hdr_t));
  uint64_t want_key = holo_index_hash_key(name, name_len);

  uint32_t lo = 0u, hi = hdr->entry_count;
  while (lo < hi) {
    uint32_t mid = lo + (hi - lo) / 2u;
    const holo_index_entry_t *e = &entries[mid];
    if (e->key_hash64 < want_key ||
        (e->key_hash64 == want_key && e->target_id < target_id)) {
      lo = mid + 1u;
    } else if (e->key_hash64 > want_key ||
               (e->key_hash64 == want_key && e->target_id > target_id)) {
      hi = mid;
    } else {
      if ((size_t)e->mirror_off + (size_t)e->mirror_len > hdr->string_pool_len) return NULL;
      if (out_mirror != NULL) {
        *out_mirror = (const char *)(buf + hdr->string_pool_off + e->mirror_off);
      }
      if (out_mirror_len != NULL) *out_mirror_len = e->mirror_len;
      return e;
    }
  }
  return NULL;
}
