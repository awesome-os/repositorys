/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/oci/oci-diff.h - Native C11 `.b8g` Volume Diff (`b8g-diff`) and
 * Copy-on-Write Delta Snapshot / Restore (`b8g-snapshot`).
 */
#pragma once

#include "oci-volume.h"

typedef struct {
  uint8_t *buf;
  size_t len;
  const b8g_slab_hdr_t *hdr;
  const b8g_slab_entry_t *entries;
} b8g_vol_view_t;

static bool b8g_vol_load(const char *path, b8g_vol_view_t *out) {
  memset(out, 0, sizeof(*out));
  size_t len = 0;
  uint8_t *buf = read_bin_all(path, &len);
  if (!buf || len < sizeof(b8g_slab_hdr_t)) {
    free(buf);
    return false;
  }
  const b8g_slab_hdr_t *hdr = (const b8g_slab_hdr_t *)buf;
  if (hdr->magic != (uint64_t)B8G_VTABLE_MAGIC_V3 || hdr->version != 3u) {
    free(buf);
    return false;
  }
  size_t max_ents = (len - sizeof(b8g_slab_hdr_t)) / sizeof(b8g_slab_entry_t);
  if (hdr->count > (uint64_t)max_ents) {
    free(buf);
    return false;
  }
  const b8g_slab_entry_t *ents =
      (const b8g_slab_entry_t *)(buf + sizeof(b8g_slab_hdr_t));
  for (uint64_t i = 0; i < hdr->count; ++i) {
    if (ents[i].blob_off > (uint64_t)len ||
        ents[i].blob_len > (uint64_t)len - ents[i].blob_off) {
      free(buf);
      return false;
    }
  }
  out->buf = buf;
  out->len = len;
  out->hdr = hdr;
  out->entries = ents;
  return true;
}

static void b8g_vol_free(b8g_vol_view_t *v) {
  free(v->buf);
  memset(v, 0, sizeof(*v));
}

static const b8g_slab_entry_t *b8g_vol_find_name(const b8g_vol_view_t *v,
                                                 const char *name) {
  for (uint64_t i = 0; i < v->hdr->count; ++i) {
    if (strncmp(v->entries[i].name, name, sizeof(v->entries[i].name)) == 0) {
      return &v->entries[i];
    }
  }
  return NULL;
}

typedef struct {
  const char *ptr;
  size_t len;
} b8g_line_t;

static size_t b8g_split_lines(const char *data, size_t len,
                              b8g_line_t **out_lines) {
  size_t cap = 16u, count = 0u;
  b8g_line_t *lines = (b8g_line_t *)malloc(cap * sizeof(b8g_line_t));
  if (!lines) {
    *out_lines = NULL;
    return 0u;
  }
  size_t pos = 0u;
  while (pos < len) {
    size_t start = pos;
    while (pos < len && data[pos] != '\n') ++pos;
    size_t llen = pos - start;
    if (llen > 0u && data[start + llen - 1u] == '\r') --llen;
    if (count == cap) {
      cap *= 2u;
      b8g_line_t *nl = (b8g_line_t *)realloc(lines, cap * sizeof(b8g_line_t));
      if (!nl) {
        free(lines);
        *out_lines = NULL;
        return 0u;
      }
      lines = nl;
    }
    lines[count].ptr = data + start;
    lines[count].len = llen;
    ++count;
    if (pos < len && data[pos] == '\n') ++pos;
  }
  *out_lines = lines;
  return count;
}

static bool b8g_line_eq(const b8g_line_t *a, const b8g_line_t *b) {
  if (a->len != b->len) return false;
  if (a->len == 0u) return true;
  return memcmp(a->ptr, b->ptr, a->len) == 0;
}

static void b8g_print_txt_diff(const uint8_t *old_data, size_t old_len,
                               const uint8_t *new_data, size_t new_len) {
  b8g_line_t *ol = NULL, *nl = NULL;
  size_t oc = b8g_split_lines((const char *)old_data, old_len, &ol);
  size_t nc = b8g_split_lines((const char *)new_data, new_len, &nl);
  size_t i = 0u, j = 0u;
  while (i < oc || j < nc) {
    if (i < oc && j < nc && b8g_line_eq(&ol[i], &nl[j])) {
      ++i;
      ++j;
      continue;
    }
    /* Look ahead up to 8 lines to resync insertions/deletions cleanly */
    size_t sync_j = nc;
    if (i < oc) {
      for (size_t k = j + 1u; k < nc && k <= j + 8u; ++k) {
        if (b8g_line_eq(&ol[i], &nl[k])) {
          sync_j = k;
          break;
        }
      }
    }
    size_t sync_i = oc;
    if (j < nc) {
      for (size_t k = i + 1u; k < oc && k <= i + 8u; ++k) {
        if (b8g_line_eq(&ol[k], &nl[j])) {
          sync_i = k;
          break;
        }
      }
    }
    if (sync_j < nc && (sync_i == oc || (sync_j - j) <= (sync_i - i))) {
      while (j < sync_j) {
        printf("  + %.*s\n", (int)nl[j].len, nl[j].ptr);
        ++j;
      }
    } else if (sync_i < oc) {
      while (i < sync_i) {
        printf("  - %.*s\n", (int)ol[i].len, ol[i].ptr);
        ++i;
      }
    } else {
      if (i < oc) {
        printf("  - %.*s\n", (int)ol[i].len, ol[i].ptr);
        ++i;
      }
      if (j < nc) {
        printf("  + %.*s\n", (int)nl[j].len, nl[j].ptr);
        ++j;
      }
    }
  }
  free(ol);
  free(nl);
}

static int cmd_b8g_diff(const char *old_path, const char *new_path) {
  b8g_vol_view_t old_v, new_v;
  if (!b8g_vol_load(old_path, &old_v)) {
    fprintf(stderr, "b8g-diff: failed to load .b8g Volume %s\n", old_path);
    return 1;
  }
  if (!b8g_vol_load(new_path, &new_v)) {
    fprintf(stderr, "b8g-diff: failed to load .b8g Volume %s\n", new_path);
    b8g_vol_free(&old_v);
    return 1;
  }

  unsigned n_unchanged = 0u, n_modified = 0u, n_added = 0u, n_removed = 0u;

  /* Walk entries in old_v: unchanged, modified, or removed */
  for (uint64_t i = 0; i < old_v.hdr->count; ++i) {
    const b8g_slab_entry_t *oe = &old_v.entries[i];
    const b8g_slab_entry_t *ne = b8g_vol_find_name(&new_v, oe->name);
    if (!ne) {
      printf("- %s %s (%llu B)\n", oci_kind_str(oe->kind), oe->name,
             (unsigned long long)oe->blob_len);
      ++n_removed;
      continue;
    }
    char o_sha[129] = {0}, n_sha[129] = {0};
    oci_sha512_mem(old_v.buf + oe->blob_off, (size_t)oe->blob_len, o_sha);
    oci_sha512_mem(new_v.buf + ne->blob_off, (size_t)ne->blob_len, n_sha);
    if (oe->kind == ne->kind && strcmp(o_sha, n_sha) == 0) {
      printf("= %s %s\n", oci_kind_str(ne->kind), ne->name);
      ++n_unchanged;
    } else {
      printf("~ %s %s (%llu -> %llu B, sha512:%.12s -> sha512:%.12s)\n",
             oci_kind_str(ne->kind), ne->name,
             (unsigned long long)oe->blob_len,
             (unsigned long long)ne->blob_len, o_sha, n_sha);
      if (oe->kind == B8G_BLOB_TXT && ne->kind == B8G_BLOB_TXT) {
        b8g_print_txt_diff(old_v.buf + oe->blob_off, (size_t)oe->blob_len,
                           new_v.buf + ne->blob_off, (size_t)ne->blob_len);
      }
      ++n_modified;
    }
  }

  /* Walk entries in new_v not present in old_v: added */
  for (uint64_t i = 0; i < new_v.hdr->count; ++i) {
    const b8g_slab_entry_t *ne = &new_v.entries[i];
    if (!b8g_vol_find_name(&old_v, ne->name)) {
      printf("+ %s %s (%llu B)\n", oci_kind_str(ne->kind), ne->name,
             (unsigned long long)ne->blob_len);
      ++n_added;
    }
  }

  printf("diff: %u unchanged, %u modified, %u added, %u removed\n",
         n_unchanged, n_modified, n_added, n_removed);
  b8g_vol_free(&old_v);
  b8g_vol_free(&new_v);
  return 0;
}

/* Helper to pack an array of entries + payload pointers into a sorted,
 * 64-byte aligned `.b8g` Volume and write it to `out_path`. */
static bool b8g_write_vol_slab(const char *out_path, b8g_slab_entry_t *entries,
                               const uint8_t **payloads, size_t count,
                               size_t *out_bytes) {
  for (size_t i = 1u; i < count; ++i) {
    b8g_slab_entry_t ke = entries[i];
    const uint8_t *kp = payloads[i];
    size_t j = i;
    while (j > 0u && ke.key_hash64 < entries[j - 1u].key_hash64) {
      entries[j] = entries[j - 1u];
      payloads[j] = payloads[j - 1u];
      --j;
    }
    entries[j] = ke;
    payloads[j] = kp;
  }

  size_t off =
      align64(sizeof(b8g_slab_hdr_t) + count * sizeof(b8g_slab_entry_t));
  for (size_t i = 0; i < count; ++i) {
    entries[i].blob_off = (uint64_t)off;
    off += align64((size_t)entries[i].blob_len);
  }

  uint8_t *buf = (uint8_t *)calloc(1u, off);
  if (!buf) return false;
  b8g_slab_hdr_t hdr = { (uint64_t)B8G_VTABLE_MAGIC_V3, 3u, (uint64_t)count,
                         (uint64_t)off, { 0u, 0u } };
  memcpy(buf, &hdr, sizeof(hdr));
  if (count > 0u) {
    memcpy(buf + sizeof(hdr), entries, count * sizeof(b8g_slab_entry_t));
  }
  for (size_t i = 0; i < count; ++i) {
    if (entries[i].blob_len > 0u) {
      memcpy(buf + entries[i].blob_off, payloads[i],
             (size_t)entries[i].blob_len);
    }
  }

  bool ok = oci_write_bytes(out_path, buf, off);
  free(buf);
  if (ok && out_bytes) *out_bytes = off;
  return ok;
}

static size_t b8g_name_len(const char *s, size_t max_len) {
  size_t n = 0u;
  while (n < max_len && s[n] != '\0') ++n;
  return n;
}

static bool b8g_is_tombstoned(const char *name, size_t max_name,
                              const b8g_line_t *tombs, size_t tomb_count) {
  size_t nlen = b8g_name_len(name, max_name);
  if (nlen == 0u) return false;
  for (size_t i = 0u; i < tomb_count; ++i) {
    if (tombs[i].len == nlen && memcmp(tombs[i].ptr, name, nlen) == 0) {
      return true;
    }
  }
  return false;
}

static int cmd_b8g_snapshot_create(const char *seed_path, const char *next_path,
                                   const char *out_path) {
  b8g_vol_view_t seed_v, next_v;
  if (!b8g_vol_load(seed_path, &seed_v)) {
    fprintf(stderr, "b8g-snapshot: failed to load seed .b8g Volume %s\n",
            seed_path);
    return 1;
  }
  if (!b8g_vol_load(next_path, &next_v)) {
    fprintf(stderr, "b8g-snapshot: failed to load next .b8g Volume %s\n",
            next_path);
    b8g_vol_free(&seed_v);
    return 1;
  }

  char seed_sha[129] = {0};
  oci_sha512_mem(seed_v.buf, seed_v.len, seed_sha);
  char seed_tag[160];
  int tag_len = snprintf(seed_tag, sizeof(seed_tag), "sha512:%s", seed_sha);

  /* Reserve slots for `b8g.seed`, optional `b8g.tombstones`, and all next entries */
  size_t max_out = (size_t)next_v.hdr->count + 2u;
  b8g_slab_entry_t *entries =
      (b8g_slab_entry_t *)calloc(max_out, sizeof(b8g_slab_entry_t));
  const uint8_t **payloads =
      (const uint8_t **)calloc(max_out, sizeof(const uint8_t *));
  if (!entries || !payloads) {
    free(entries);
    free(payloads);
    b8g_vol_free(&seed_v);
    b8g_vol_free(&next_v);
    return 1;
  }

  size_t n = 0u;
  /* Always emit `b8g.seed` (txt) referencing the seed volume SHA-512 */
  entries[n].key_hash64 = holo_fnv1a64("b8g.seed");
  entries[n].blob_len = (uint64_t)tag_len;
  memcpy(entries[n].name, "b8g.seed", 9u);
  entries[n].kind = B8G_BLOB_TXT;
  payloads[n] = (const uint8_t *)seed_tag;
  ++n;

  size_t delta_entries = 0u;
  for (uint64_t i = 0; i < next_v.hdr->count; ++i) {
    const b8g_slab_entry_t *ne = &next_v.entries[i];
    if (strncmp(ne->name, "b8g.seed", sizeof(ne->name)) == 0) continue;
    if (strncmp(ne->name, "b8g.tombstones", sizeof(ne->name)) == 0) continue;
    const b8g_slab_entry_t *se = b8g_vol_find_name(&seed_v, ne->name);
    if (se && se->kind == ne->kind && se->blob_len == ne->blob_len) {
      char s_sha[129] = {0}, n_sha[129] = {0};
      oci_sha512_mem(seed_v.buf + se->blob_off, (size_t)se->blob_len, s_sha);
      oci_sha512_mem(next_v.buf + ne->blob_off, (size_t)ne->blob_len, n_sha);
      if (strcmp(s_sha, n_sha) == 0) continue; /* CoW: unchanged, skip */
    }
    entries[n] = *ne;
    entries[n].key_hash64 = holo_fnv1a64(ne->name);
    entries[n].blob_off = 0u;
    payloads[n] = next_v.buf + ne->blob_off;
    ++n;
    ++delta_entries;
  }

  /* Collect deletion tombstones: entries present in seed_v but absent in next_v */
  size_t deleted_count = 0u;
  size_t tomb_len = 0u;
  for (uint64_t i = 0; i < seed_v.hdr->count; ++i) {
    const b8g_slab_entry_t *se = &seed_v.entries[i];
    if (strncmp(se->name, "b8g.seed", sizeof(se->name)) == 0) continue;
    if (strncmp(se->name, "b8g.tombstones", sizeof(se->name)) == 0) continue;
    if (!b8g_vol_find_name(&next_v, se->name)) {
      tomb_len += b8g_name_len(se->name, sizeof(se->name)) + 1u;
      ++deleted_count;
    }
  }

  uint8_t *tomb_buf = NULL;
  if (deleted_count > 0u) {
    tomb_buf = (uint8_t *)malloc(tomb_len);
    if (!tomb_buf) {
      free(entries);
      free(payloads);
      b8g_vol_free(&seed_v);
      b8g_vol_free(&next_v);
      return 1;
    }
    size_t pos = 0u;
    for (uint64_t i = 0; i < seed_v.hdr->count; ++i) {
      const b8g_slab_entry_t *se = &seed_v.entries[i];
      if (strncmp(se->name, "b8g.seed", sizeof(se->name)) == 0) continue;
      if (strncmp(se->name, "b8g.tombstones", sizeof(se->name)) == 0) continue;
      if (!b8g_vol_find_name(&next_v, se->name)) {
        size_t nlen = b8g_name_len(se->name, sizeof(se->name));
        memcpy(tomb_buf + pos, se->name, nlen);
        pos += nlen;
        tomb_buf[pos++] = (uint8_t)'\n';
      }
    }
    entries[n].key_hash64 = holo_fnv1a64("b8g.tombstones");
    entries[n].blob_len = (uint64_t)tomb_len;
    memcpy(entries[n].name, "b8g.tombstones", 15u);
    entries[n].kind = B8G_BLOB_TXT;
    payloads[n] = tomb_buf;
    ++n;
  }

  size_t out_bytes = 0u;
  bool ok = b8g_write_vol_slab(out_path, entries, payloads, n, &out_bytes);
  free(tomb_buf);
  free(entries);
  free(payloads);
  if (!ok) {
    fprintf(stderr, "b8g-snapshot: failed writing %s\n", out_path);
    b8g_vol_free(&seed_v);
    b8g_vol_free(&next_v);
    return 1;
  }

  printf("[b8g-snapshot] wrote CoW diff -> %s (%llu/%llu entries, deleted=%llu, %llu B vs %llu B)\n",
         out_path, (unsigned long long)delta_entries,
         (unsigned long long)next_v.hdr->count,
         (unsigned long long)deleted_count,
         (unsigned long long)out_bytes, (unsigned long long)next_v.len);
  b8g_vol_free(&seed_v);
  b8g_vol_free(&next_v);
  return 0;
}

static int cmd_b8g_snapshot_restore(const char *seed_path,
                                    const char *diff_path,
                                    const char *out_path) {
  b8g_vol_view_t seed_v, diff_v;
  if (!b8g_vol_load(seed_path, &seed_v)) {
    fprintf(stderr, "b8g-snapshot --restore: failed to load seed %s\n",
            seed_path);
    return 1;
  }
  if (!b8g_vol_load(diff_path, &diff_v)) {
    fprintf(stderr, "b8g-snapshot --restore: failed to load diff %s\n",
            diff_path);
    b8g_vol_free(&seed_v);
    return 1;
  }

  /* Fail closed if `b8g.seed` is missing or mismatches seed SHA-512 */
  const b8g_slab_entry_t *seed_ent = b8g_vol_find_name(&diff_v, "b8g.seed");
  if (!seed_ent || seed_ent->kind != B8G_BLOB_TXT) {
    fprintf(stderr,
            "b8g-snapshot --restore: DENY missing txt entry 'b8g.seed' in %s\n",
            diff_path);
    b8g_vol_free(&seed_v);
    b8g_vol_free(&diff_v);
    return 1;
  }
  char actual_sha[129] = {0};
  oci_sha512_mem(seed_v.buf, seed_v.len, actual_sha);
  char expected_tag[160];
  int exp_len =
      snprintf(expected_tag, sizeof(expected_tag), "sha512:%s", actual_sha);
  if (seed_ent->blob_len != (uint64_t)exp_len ||
      memcmp(diff_v.buf + seed_ent->blob_off, expected_tag, (size_t)exp_len) !=
          0) {
    fprintf(stderr,
            "b8g-snapshot --restore: DENY seed SHA-512 mismatch "
            "(expected %.19s..., got %.*s)\n",
            expected_tag, (int)seed_ent->blob_len,
            (const char *)(diff_v.buf + seed_ent->blob_off));
    b8g_vol_free(&seed_v);
    b8g_vol_free(&diff_v);
    return 1;
  }

  /* Parse optional `b8g.tombstones` deletion list from diff_v */
  b8g_line_t *tomb_lines = NULL;
  size_t tomb_count = 0u;
  const b8g_slab_entry_t *tomb_ent =
      b8g_vol_find_name(&diff_v, "b8g.tombstones");
  if (tomb_ent && tomb_ent->kind == B8G_BLOB_TXT && tomb_ent->blob_len > 0u) {
    tomb_count = b8g_split_lines((const char *)(diff_v.buf + tomb_ent->blob_off),
                                 (size_t)tomb_ent->blob_len, &tomb_lines);
  }

  size_t max_out = (size_t)seed_v.hdr->count + (size_t)diff_v.hdr->count;
  if (max_out == 0u) max_out = 1u;
  b8g_slab_entry_t *entries =
      (b8g_slab_entry_t *)calloc(max_out, sizeof(b8g_slab_entry_t));
  const uint8_t **payloads =
      (const uint8_t **)calloc(max_out, sizeof(const uint8_t *));
  if (!entries || !payloads) {
    free(tomb_lines);
    free(entries);
    free(payloads);
    b8g_vol_free(&seed_v);
    b8g_vol_free(&diff_v);
    return 1;
  }

  size_t n = 0u;
  size_t skipped_tombs = 0u;
  /* 1. Copy all seed entries not overridden by diff_v and not tombstoned */
  for (uint64_t i = 0; i < seed_v.hdr->count; ++i) {
    const b8g_slab_entry_t *se = &seed_v.entries[i];
    if (strncmp(se->name, "b8g.seed", sizeof(se->name)) == 0) continue;
    if (strncmp(se->name, "b8g.tombstones", sizeof(se->name)) == 0) continue;
    if (b8g_vol_find_name(&diff_v, se->name) != NULL) continue;
    if (b8g_is_tombstoned(se->name, sizeof(se->name), tomb_lines, tomb_count)) {
      ++skipped_tombs;
      continue;
    }
    entries[n] = *se;
    entries[n].key_hash64 = holo_fnv1a64(se->name);
    entries[n].blob_off = 0u;
    payloads[n] = seed_v.buf + se->blob_off;
    ++n;
  }
  /* 2. Overlay all diff entries (excluding `b8g.seed` and `b8g.tombstones`) */
  for (uint64_t i = 0; i < diff_v.hdr->count; ++i) {
    const b8g_slab_entry_t *de = &diff_v.entries[i];
    if (strncmp(de->name, "b8g.seed", sizeof(de->name)) == 0) continue;
    if (strncmp(de->name, "b8g.tombstones", sizeof(de->name)) == 0) continue;
    entries[n] = *de;
    entries[n].key_hash64 = holo_fnv1a64(de->name);
    entries[n].blob_off = 0u;
    payloads[n] = diff_v.buf + de->blob_off;
    ++n;
  }

  size_t out_bytes = 0u;
  bool ok = b8g_write_vol_slab(out_path, entries, payloads, n, &out_bytes);
  free(tomb_lines);
  free(entries);
  free(payloads);
  b8g_vol_free(&seed_v);
  b8g_vol_free(&diff_v);
  if (!ok) {
    fprintf(stderr, "b8g-snapshot --restore: failed writing %s\n", out_path);
    return 1;
  }
  printf("[b8g-snapshot] restored -> %s (%llu entries, deleted=%llu, %llu B, seed verified)\n",
         out_path, (unsigned long long)n, (unsigned long long)skipped_tombs,
         (unsigned long long)out_bytes);
  return 0;
}

static int cmd_b8g_snapshot(int argc, char **argv, int start) {
  if (argc - start >= 1 && strcmp(argv[start], "--restore") == 0) {
    if (argc - start < 4) {
      fprintf(stderr,
              "usage: b8g-snapshot --restore <seed.b8g> <diff.b8g> <out.b8g>\n");
      return 1;
    }
    return cmd_b8g_snapshot_restore(argv[start + 1], argv[start + 2],
                                    argv[start + 3]);
  }
  if (argc - start < 3) {
    fprintf(stderr,
            "usage: b8g-snapshot <seed.b8g> <next.b8g> <out.diff.b8g>\n"
            "       b8g-snapshot --restore <seed.b8g> <diff.b8g> <out.b8g>\n");
    return 1;
  }
  return cmd_b8g_snapshot_create(argv[start], argv[start + 1], argv[start + 2]);
}
