/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/oci-build.h - Native C11 OCI 1.1 Component Builder (`b8g-build`).
 *
 * Reads top-to-bottom:
 *   1. Compile `<src.c|src.cpp>` via self-hosted `b8g-cc` into a shared component.
 *   2. Introspect its `COMPONENT_MODULE` to emit `application/vnd.b8g.interface.v1+json`.
 *   3. Hash & store both blobs under `<out>/blobs/sha512/<digest>`.
 *   4. Write standard OCI 1.1 `oci-layout`, `manifest.json`, and `index.json`.
 */
#pragma once

#include "inspect-component.h"
#include "../../b8g-build/src/stealify/stealify-to-c11.h"
#include "../../b8g-build/src/stealify/stealify-to-b8g.h"
#include "../../b8g-build/src/stealify/stealify-to-v8.h"
#include "../../b8g-build/src/stealify/stealify-to-b8g-si.h"

static long oci_file_size(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return -1;
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fclose(f);
  return sz;
}

static bool oci_write_bytes(const char *path, const void *data, size_t len) {
  FILE *f = fopen(path, "wb");
  if (!f) return false;
  bool ok = (fwrite(data, 1u, len, f) == len);
  fclose(f);
  return ok;
}

static bool oci_copy_file(const char *src, const char *dst) {
  FILE *in = fopen(src, "rb");
  if (!in) return false;
  FILE *out = fopen(dst, "wb");
  if (!out) { fclose(in); return false; }
  uint8_t buf[65536];
  size_t n;
  bool ok = true;
  while ((n = fread(buf, 1u, sizeof(buf), in)) > 0u) {
    if (fwrite(buf, 1u, n, out) != n) { ok = false; break; }
  }
  fclose(in);
  fclose(out);
  return ok;
}

/* Flexible CAS storage driver:
 *   - default (`dir`):          <out>/blobs/sha512/<hex>
 *   - `--cas=<store>` (dev):    <store>/blobs/sha512/<hex> + NTFS/POSIX hardlink into <out>
 *   - `--cas=<store> --store=flat` (deploy): <store>/blobs/sha512/<hex> only (0 local blobs) */
static const char *g_cas_store_dir = NULL;
static bool g_cas_flat_only = false;

static void oci_ensure_sha_dir(const char *root_dir, char *out_sha_dir, size_t cap) {
  char blobs_dir[640];
  holo_mkdir(root_dir);
  snprintf(blobs_dir, sizeof(blobs_dir), "%s%sblobs", root_dir, HOLO_SEP_STR);
  holo_mkdir(blobs_dir);
  snprintf(out_sha_dir, cap, "%s%ssha512", blobs_dir, HOLO_SEP_STR);
  holo_mkdir(out_sha_dir);
}

static bool oci_put_blob_bytes(const char *local_sha_dir, const char *hex,
                               const void *data, size_t len) {
  char local_path[768];
  snprintf(local_path, sizeof(local_path), "%s%s%s", local_sha_dir, HOLO_SEP_STR, hex);
  if (g_cas_store_dir && g_cas_store_dir[0] != '\0') {
    char shared_sha[640], shared_path[768];
    oci_ensure_sha_dir(g_cas_store_dir, shared_sha, sizeof(shared_sha));
    snprintf(shared_path, sizeof(shared_path), "%s%s%s", shared_sha, HOLO_SEP_STR, hex);
    if (!holo_exists(shared_path) && !oci_write_bytes(shared_path, data, len)) return false;
    if (g_cas_flat_only) return true;
    remove(local_path);
    if (holo_hardlink(local_path, shared_path)) return true;
  }
  return oci_write_bytes(local_path, data, len);
}

static bool oci_put_blob_file(const char *local_sha_dir, const char *hex,
                              const char *src_path) {
  char local_path[768];
  snprintf(local_path, sizeof(local_path), "%s%s%s", local_sha_dir, HOLO_SEP_STR, hex);
  if (g_cas_store_dir && g_cas_store_dir[0] != '\0') {
    char shared_sha[640], shared_path[768];
    oci_ensure_sha_dir(g_cas_store_dir, shared_sha, sizeof(shared_sha));
    snprintf(shared_path, sizeof(shared_path), "%s%s%s", shared_sha, HOLO_SEP_STR, hex);
    if (!holo_exists(shared_path) && !oci_copy_file(src_path, shared_path)) return false;
    if (g_cas_flat_only) return true;
    remove(local_path);
    if (holo_hardlink(local_path, shared_path)) return true;
  }
  return oci_copy_file(src_path, local_path);
}

static void oci_sha512_mem(const void *data, size_t len, char out_hex[129]) {
  sha512_ctx_t ctx;
  sha512_init(&ctx);
  sha512_update(&ctx, (const uint8_t *)data, len);
  sha512_final_hex(&ctx, out_hex);
}

/* Content-based CAS blob kind (`bin` | `txt` | `exe` | `vol`) — zero extension guessing.
 * Richer types (json, png, custom schemas) live in OCI mediaType / annotations. */
enum { B8G_BLOB_BIN = 0u, B8G_BLOB_TXT = 1u, B8G_BLOB_EXE = 2u, B8G_BLOB_VOL = 3u };

static uint8_t oci_detect_kind_bytes(const void *data, size_t len) {
  const uint8_t *p = (const uint8_t *)data;
  if (len >= 4u) {
    uint32_t m = (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                 ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    if (m == (uint32_t)B8G_VTABLE_MAGIC_V3) return B8G_BLOB_VOL;
    if (m == (uint32_t)B8G_BIN_MAGIC) return B8G_BLOB_EXE;
    if (p[0] == 0x7Fu && p[1] == 'E' && p[2] == 'L' && p[3] == 'F') return B8G_BLOB_EXE;
    if (p[0] == 0x00u && p[1] == 'a' && p[2] == 's' && p[3] == 'm') return B8G_BLOB_EXE;
    if ((p[0] == 0xCFu && p[1] == 0xFAu && p[2] == 0xEDu && p[3] == 0xFEu) ||
        (p[0] == 0xFEu && p[1] == 0xEDu && p[2] == 0xFAu && p[3] == 0xCFu)) {
      return B8G_BLOB_EXE;
    }
  }
  if (len >= 2u && p[0] == 'M' && p[1] == 'Z') return B8G_BLOB_EXE;
  size_t n = len < 4096u ? len : 4096u;
  for (size_t i = 0; i < n; ++i) {
    uint8_t c = p[i];
    if (c == 0u || c == 0x7Fu) return B8G_BLOB_BIN;
    if (c < 0x20u && c != '\t' && c != '\n' && c != '\r' && c != '\f') return B8G_BLOB_BIN;
  }
  return B8G_BLOB_TXT;
}

static uint8_t oci_detect_kind_file(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return B8G_BLOB_BIN;
  uint8_t buf[4096];
  size_t n = fread(buf, 1u, sizeof(buf), f);
  fclose(f);
  return oci_detect_kind_bytes(buf, n);
}

static const char *oci_kind_str(uint8_t k) {
  if (k == B8G_BLOB_TXT) return "txt";
  if (k == B8G_BLOB_EXE) return "exe";
  if (k == B8G_BLOB_VOL) return "vol";
  return "bin";
}

static const char *oci_display_str(int64_t v) {
  if (v == B8G_DISPLAY_BACKGROUND) return "background";
  if (v == B8G_DISPLAY_INTERACTIVE) return "interactive";
  if (v == B8G_DISPLAY_SECTIUM_ART) return "sectium-art";
  return "headless";
}

static const char *oci_locality_str(int64_t v) {
  if (v == B8G_LOCALITY_LAN) return "lan";
  if (v == B8G_LOCALITY_REGION) return "region";
  if (v == B8G_LOCALITY_PUBLIC_EDGE) return "public-edge";
  return "local-ram";
}

static const char *oci_persona_str(int64_t v) {
  if (v == B8G_PERSONA_CREATOR) return "creator";
  if (v == B8G_PERSONA_DEVOPS) return "devops";
  if (v == B8G_PERSONA_KERNEL_AUDIT) return "kernel-audit";
  return "consumer";
}

static const char *oci_lifetime_str(int64_t v) {
  if (v == B8G_LIFETIME_EPHEMERAL) return "ephemeral";
  if (v == B8G_LIFETIME_WARM_RAM) return "warm-ram";
  if (v == B8G_LIFETIME_DAEMON) return "daemon";
  return "oneshot";
}

static bool oci_is_lifecycle_hook(const char *name) {
  return strcmp(name, "init") == 0 || strcmp(name, "readiness") == 0 ||
         strcmp(name, "liveness") == 0 || strcmp(name, "preStop") == 0 ||
         strcmp(name, "dispose") == 0;
}

static int cmd_oci_build_v8(const char *src_path, const char *mod_name,
                            const char *out_dir) {
  holo_mkdir(out_dir);
  char out_cc[640];
  snprintf(out_cc, sizeof(out_cc), "%s%s%s.cc", out_dir, HOLO_SEP_STR, mod_name);
  if (!stealify_lower_mts_to_v8(src_path, mod_name, out_cc)) return 1;
  printf("[b8g-build] built direct V8 Fast-API binding (--target=v8, 0 api.js, 0 gen.js) -> %s\n", out_cc);
  return 0;
}

static int cmd_oci_build_b8g_si(const char *root, const char *src_path,
                                const char *mod_name, const char *out_dir) {
  holo_mkdir(out_dir);
  char out_c[640], out_o[640], b8g_cc[640], cmd[2048];
  snprintf(out_c, sizeof(out_c), "%s%s%s-b8g-si.c", out_dir, HOLO_SEP_STR, mod_name);
  snprintf(out_o, sizeof(out_o), "%s%s%s-b8g-si.o", out_dir, HOLO_SEP_STR, mod_name);
  if (!stealify_lower_mts_to_b8g_si(src_path, mod_name, out_c)) return 1;

  snprintf(b8g_cc, sizeof(b8g_cc), "%s%scompiler%sout%soci%sbin%sb8g-cc%s",
           root, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR,
           HOLO_SEP_STR, HOLO_EXE_EXT);
  snprintf(cmd, sizeof(cmd),
           HOLO_CMD_OPEN "\"%s\" -ffreestanding -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror "
           "-I\"%s%skernel\" -I\"%s%ssysroot%sinclude\" -c \"%s\" -o \"%s\"" HOLO_CMD_CLOSE,
           b8g_cc, root, HOLO_SEP_STR, root, HOLO_SEP_STR, HOLO_SEP_STR, out_c, out_o);
  if (system(cmd) != 0) {
    fprintf(stderr, "b8g-build (--target=b8g-si): freestanding compile failed for %s\n", out_c);
    return 1;
  }
  printf("[b8g-build] built freestanding B8G-SI WASI-replacement guest (--target=b8g-si, 0 POSIX, 0 libc) -> %s\n", out_o);
  return 0;
}

/* Binary holo-index.bin layout (mirrors compiler/b8g-build/b8g-index.mts):
 * 48-byte header + N * 144-byte sorted (key_hash64, size, sha512_hex[128]) entries. */
typedef struct {
  uint64_t magic;   /* B8G_VTABLE_MAGIC_V3 */
  uint64_t version; /* 3 */
  uint64_t count;
  uint64_t reserved[3];
} holo_bin_idx_hdr_t;

typedef struct {
  uint64_t key_hash64;
  uint64_t blob_size;
  char sha512_hex[128];
} holo_bin_idx_entry_t;

static uint64_t holo_fnv1a64(const char *s) {
  uint64_t h = 14695981039346656037ULL;
  for (const unsigned char *p = (const unsigned char *)s; p && *p; ++p) {
    h ^= (uint64_t)(*p);
    h *= 1099511628211ULL;
  }
  return h;
}

static bool holo_write_bin_index(const char *path, holo_bin_idx_entry_t *entries, uint32_t count) {
  for (uint32_t i = 1u; i < count; ++i) {
    holo_bin_idx_entry_t k = entries[i];
    uint32_t j = i;
    while (j > 0u && k.key_hash64 < entries[j - 1u].key_hash64) {
      entries[j] = entries[j - 1u];
      --j;
    }
    entries[j] = k;
  }
  holo_bin_idx_hdr_t hdr = { (uint64_t)B8G_VTABLE_MAGIC_V3, 3u, (uint64_t)count, { 0u, 0u, 0u } };
  FILE *fp = fopen(path, "wb");
  if (!fp) return false;
  bool ok = (fwrite(&hdr, sizeof(hdr), 1u, fp) == 1u) &&
            (count == 0u || fwrite(entries, sizeof(holo_bin_idx_entry_t), count, fp) == count);
  fclose(fp);
  return ok;
}

static int cmd_oci_build_b8g_isa(const char *src_path, const char *mod_name,
                                 const char *out_dir) {
  char sha_dir[640];
  holo_mkdir(out_dir);
  if (!g_cas_flat_only) {
    oci_ensure_sha_dir(out_dir, sha_dir, sizeof(sha_dir));
  } else {
    snprintf(sha_dir, sizeof(sha_dir), "%s", out_dir);
  }

  char tmp_b8g[640];
  snprintf(tmp_b8g, sizeof(tmp_b8g), "%s%s.build-%s.b8g", out_dir, HOLO_SEP_STR, mod_name);
  if (!stealify_compile_to_b8g_isa(src_path, tmp_b8g)) return 1;

  char bin_hex[129] = {0};
  if (!sha512_file(tmp_b8g, bin_hex)) {
    remove(tmp_b8g);
    return 1;
  }
  long bin_sz = oci_file_size(tmp_b8g);

  if (!oci_put_blob_file(sha_dir, bin_hex, tmp_b8g)) {
    remove(tmp_b8g);
    return 1;
  }

  /* Function-Granular CAS: slice each exported function into its own
   * position-independent `application/vnd.b8g.fn.v1` SHA-512 blob! */
  char fn_layers_json[8192];
  char fn_api_entries[4096];
  holo_bin_idx_entry_t idx_entries[B8G_BIN_MAX_EXPORTS];
  size_t fl_pos = 0, fa_pos = 0;
  fn_layers_json[0] = '\0';
  fn_api_entries[0] = '\0';
  uint32_t fn_cas_count = 0;
  {
    FILE *bf = fopen(tmp_b8g, "rb");
    if (bf) {
      uint32_t hdr[2] = {0, 0};
      b8g_bin_export_t exps[B8G_BIN_MAX_EXPORTS];
      uint32_t total_insns = 0;
      uint32_t code[B8G_BIN_MAX_INSNS];
      if (fread(hdr, sizeof(uint32_t), 2u, bf) == 2u && hdr[0] == B8G_BIN_MAGIC &&
          hdr[1] <= B8G_BIN_MAX_EXPORTS &&
          (hdr[1] == 0u || fread(exps, sizeof(b8g_bin_export_t), hdr[1], bf) == hdr[1]) &&
          fread(&total_insns, sizeof(uint32_t), 1u, bf) == 1u &&
          total_insns <= B8G_BIN_MAX_INSNS &&
          (total_insns == 0u || fread(code, sizeof(uint32_t), total_insns, bf) == total_insns)) {
        for (uint32_t i = 0; i < hdr[1]; ++i) {
          uint32_t fn_code[B8G_BIN_MAX_INSNS];
          uint32_t base_pc = exps[i].pc;
          uint32_t len = exps[i].insn_len;
          bool has_call = false;
          for (uint32_t k = 0; k < len; ++k) {
            uint32_t w = code[base_pc + k];
            uint32_t op = (w >> 26) & 0x3Fu;
            if (op == B8G_OP_CALL) has_call = true;
            if (op == B8G_OP_JMP || op == B8G_OP_BEQ || op == B8G_OP_BNE || op == B8G_OP_BLT) {
              uint32_t target = w & 0x3FFFu;
              if (target >= base_pc) target -= base_pc;
              w = (w & ~0x3FFFu) | (target & 0x3FFFu);
            }
            fn_code[k] = w;
          }
          if (has_call || len == 0u) continue;
          size_t fbytes = (size_t)len * sizeof(uint32_t);
          char fhex[129] = {0};
          oci_sha512_mem(fn_code, fbytes, fhex);
          oci_put_blob_bytes(sha_dir, fhex, fn_code, fbytes);
          fl_pos += (size_t)snprintf(
              fn_layers_json + fl_pos, sizeof(fn_layers_json) - fl_pos,
              ",\n    {\n"
              "      \"mediaType\": \"application/vnd.b8g.fn.v1\",\n"
              "      \"digest\": \"sha512:%s\",\n"
              "      \"size\": %llu,\n"
              "      \"annotations\": { \"app.b8g.fn\": \"%s\", \"app.b8g.kind\": \"exe\" }\n"
              "    }",
              fhex, (unsigned long long)fbytes, exps[i].name);
          fa_pos += (size_t)snprintf(
              fn_api_entries + fa_pos, sizeof(fn_api_entries) - fa_pos,
              "  %s: { blob: 'blobs/sha512/%s', size: %llu, result: 'u64' },\n",
              exps[i].name, fhex, (unsigned long long)fbytes);
          if (fn_cas_count < B8G_BIN_MAX_EXPORTS) {
            idx_entries[fn_cas_count].key_hash64 = holo_fnv1a64(exps[i].name);
            idx_entries[fn_cas_count].blob_size = (uint64_t)fbytes;
            memcpy(idx_entries[fn_cas_count].sha512_hex, fhex, 128u);
          }
          fn_cas_count++;
        }
      }
      fclose(bf);
    }
  }
  remove(tmp_b8g);

  char cfg_json[1024];
  int cfg_len = snprintf(
      cfg_json, sizeof(cfg_json),
      "{\n"
      "  \"mediaType\": \"application/vnd.b8g.interface.v1+json\",\n"
      "  \"module\": \"%s\",\n"
      "  \"target\": \"b8g-b8g\",\n"
      "  \"digest\": \"sha512:%s\"\n"
      "}\n",
      mod_name, bin_hex);
  char cfg_hex[129] = {0};
  oci_sha512_mem(cfg_json, (size_t)cfg_len, cfg_hex);
  oci_put_blob_bytes(sha_dir, cfg_hex, cfg_json, (size_t)cfg_len);

  char path[640];
  const char *layout = "{\"imageLayoutVersion\":\"1.0.0\"}\n";
  snprintf(path, sizeof(path), "%s%soci-layout", out_dir, HOLO_SEP_STR);
  oci_write_bytes(path, layout, strlen(layout));

  /* Read zero-@ exported container lattice constants & lifecycle hooks from AST */
  const char *pol_display = "headless";
  const char *pol_locality = "local-ram";
  const char *pol_persona = "consumer";
  const char *pol_lifetime = "oneshot";
  int64_t pol_lifetime_val = B8G_LIFETIME_ONESHOT;
  char lifecycle_hooks[256] = {0};
  {
    sl_ast_prog_t *meta = (sl_ast_prog_t *)calloc(1u, sizeof(sl_ast_prog_t));
    if (meta && sl_parse_mts_file(src_path, meta)) {
      for (uint32_t i = 0; i < meta->const_count; ++i) {
        if (!meta->consts[i].exported) continue;
        if (strcmp(meta->consts[i].name, "CONTAINER_DISPLAY") == 0)
          pol_display = oci_display_str(meta->consts[i].val);
        else if (strcmp(meta->consts[i].name, "CONTAINER_LOCALITY") == 0)
          pol_locality = oci_locality_str(meta->consts[i].val);
        else if (strcmp(meta->consts[i].name, "CONTAINER_PERSONA") == 0)
          pol_persona = oci_persona_str(meta->consts[i].val);
        else if (strcmp(meta->consts[i].name, "CONTAINER_LIFETIME") == 0) {
          pol_lifetime_val = meta->consts[i].val;
          pol_lifetime = oci_lifetime_str(meta->consts[i].val);
        }
      }
      size_t hpos = 0;
      for (uint32_t i = 0; i < meta->func_count; ++i) {
        if (!meta->funcs[i].exported || !oci_is_lifecycle_hook(meta->funcs[i].name)) continue;
        hpos += (size_t)snprintf(lifecycle_hooks + hpos, sizeof(lifecycle_hooks) - hpos,
                                 "%s%s", hpos > 0 ? "," : "", meta->funcs[i].name);
      }
    }
    free(meta);
  }

  char hook_ann[320] = {0};
  if (lifecycle_hooks[0] != '\0') {
    snprintf(hook_ann, sizeof(hook_ann),
             ",\n    \"app.b8g.lifecycle.hooks\": \"%s\"", lifecycle_hooks);
  }

  char manifest[12288];
  int mlen = snprintf(
      manifest, sizeof(manifest),
      "{\n"
      "  \"schemaVersion\": 2,\n"
      "  \"mediaType\": \"application/vnd.oci.image.manifest.v1+json\",\n"
      "  \"artifactType\": \"application/vnd.b8g.component.v3\",\n"
      "  \"config\": {\n"
      "    \"mediaType\": \"application/vnd.b8g.interface.v1+json\",\n"
      "    \"digest\": \"sha512:%s\",\n"
      "    \"size\": %d,\n"
      "    \"annotations\": { \"app.b8g.kind\": \"txt\" }\n"
      "  },\n"
      "  \"layers\": [\n"
      "    {\n"
      "      \"mediaType\": \"application/vnd.b8g.isa.v1\",\n"
      "      \"digest\": \"sha512:%s\",\n"
      "      \"size\": %ld,\n"
      "      \"annotations\": { \"app.b8g.kind\": \"exe\" }\n"
      "    }%s\n"
      "  ],\n"
      "  \"annotations\": {\n"
      "    \"app.b8g.interface.module\": \"%s\",\n"
      "    \"app.b8g.target\": \"b8g-b8g\",\n"
      "    \"app.b8g.lattice.lifetime\": \"%s\",\n"
      "    \"app.b8g.lattice.display\": \"%s\",\n"
      "    \"app.b8g.lattice.locality\": \"%s\",\n"
      "    \"app.b8g.lattice.persona\": \"%s\"%s\n"
      "  }\n"
      "}\n",
      cfg_hex, cfg_len, bin_hex, bin_sz, fn_layers_json, mod_name,
      pol_lifetime, pol_display, pol_locality, pol_persona, hook_ann);

  snprintf(path, sizeof(path), "%s%smanifest.json", out_dir, HOLO_SEP_STR);
  oci_write_bytes(path, manifest, (size_t)mlen);

  /* Emit single unified, runtime-independent <module>.mts beside blobs/sha512/ */
  char mod_mts[6144];
  int m_mts_len = snprintf(
      mod_mts, sizeof(mod_mts),
      "// SPDX-License-Identifier: BSD-3-Clause\n"
      "// Auto-generated by b8g-build (--target=b8g-b8g) — runtime-independent ESM/TS.\n"
      "export interface B8gFnBlob {\n"
      "  readonly blob: string;\n"
      "  readonly size: number;\n"
      "  readonly result: string;\n"
      "}\n\n"
      "export const name: string = '%s';\n"
      "export const api: Record<string, B8gFnBlob> = {\n%s};\n",
      mod_name, fn_api_entries);
  snprintf(path, sizeof(path), "%s%s%s.mts", out_dir, HOLO_SEP_STR, mod_name);
  oci_write_bytes(path, mod_mts, (size_t)m_mts_len);

  /* Dynamic rule (mirrors b8g-index.mts shouldStampBinaryIndex):
   * stamp volume.b8g (B8G Volume) iff >=64 blobs, >=16 KB manifest, or warm-ram/daemon! */
  bool stamp_bin = (fn_cas_count >= 64u) || (mlen >= 16384) ||
                   (pol_lifetime_val >= B8G_LIFETIME_WARM_RAM);
  if (stamp_bin) {
    snprintf(path, sizeof(path), "%s%svolume.b8g", out_dir, HOLO_SEP_STR);
    holo_write_bin_index(path, idx_entries, fn_cas_count);
  }

  printf("[b8g-build] built universal b8g-b8g OCI Mem-Container '%s' -> %s\n", mod_name, out_dir);
  printf("  b8g-isa:  sha512:%.16s... (%ld bytes, 0 C, 0 LLVM)\n", bin_hex, bin_sz);
  printf("  fn-cas:   %u standalone function SHA-512 blobs (application/vnd.b8g.fn.v1%s)\n",
         (unsigned)fn_cas_count, stamp_bin ? " + volume.b8g" : "");
  return 0;
}

static int cmd_oci_build_volume(const char *file_path, const char *out_dir) {
  char blobs_dir[640], sha_dir[640];
  holo_mkdir(out_dir);
  snprintf(blobs_dir, sizeof(blobs_dir), "%s%sblobs", out_dir, HOLO_SEP_STR);
  holo_mkdir(blobs_dir);
  snprintf(sha_dir, sizeof(sha_dir), "%s%ssha512", blobs_dir, HOLO_SEP_STR);
  holo_mkdir(sha_dir);

  char hex[129] = {0};
  if (!sha512_file(file_path, hex)) {
    fprintf(stderr, "b8g-build --volume: failed to read %s\n", file_path);
    return 1;
  }
  long sz = oci_file_size(file_path);
  uint8_t blob_kind = oci_detect_kind_file(file_path);

  char blob_path[768];
  snprintf(blob_path, sizeof(blob_path), "%s%s%s", sha_dir, HOLO_SEP_STR, hex);
  if (!oci_copy_file(file_path, blob_path)) {
    fprintf(stderr, "b8g-build --volume: failed writing blob %s\n", blob_path);
    return 1;
  }

  const char *empty_cfg = "{}\n";
  char empty_hex[129] = {0};
  oci_sha512_mem(empty_cfg, strlen(empty_cfg), empty_hex);
  char empty_blob[768];
  snprintf(empty_blob, sizeof(empty_blob), "%s%s%s", sha_dir, HOLO_SEP_STR, empty_hex);
  oci_write_bytes(empty_blob, empty_cfg, strlen(empty_cfg));

  char path[640];
  const char *layout = "{\"imageLayoutVersion\":\"1.0.0\"}\n";
  snprintf(path, sizeof(path), "%s%soci-layout", out_dir, HOLO_SEP_STR);
  oci_write_bytes(path, layout, strlen(layout));

  /* Passive Volume: intentionally has NO app.b8g.lattice.* annotations. */
  char manifest[2048];
  int mlen = snprintf(
      manifest, sizeof(manifest),
      "{\n"
      "  \"schemaVersion\": 2,\n"
      "  \"mediaType\": \"application/vnd.oci.image.manifest.v1+json\",\n"
      "  \"artifactType\": \"application/vnd.b8g.volume.v1\",\n"
      "  \"config\": {\n"
      "    \"mediaType\": \"application/vnd.oci.empty.v1+json\",\n"
      "    \"digest\": \"sha512:%s\",\n"
      "    \"size\": %llu,\n"
      "    \"annotations\": { \"app.b8g.kind\": \"txt\" }\n"
      "  },\n"
      "  \"layers\": [\n"
      "    {\n"
      "      \"mediaType\": \"application/vnd.b8g.cas-blob.v1\",\n"
      "      \"digest\": \"sha512:%s\",\n"
      "      \"size\": %ld,\n"
      "      \"annotations\": { \"app.b8g.kind\": \"%s\" }\n"
      "    }\n"
      "  ]\n"
      "}\n",
      empty_hex, (unsigned long long)strlen(empty_cfg), hex, sz, oci_kind_str(blob_kind));

  snprintf(path, sizeof(path), "%s%smanifest.json", out_dir, HOLO_SEP_STR);
  oci_write_bytes(path, manifest, (size_t)mlen);

  printf("[b8g-build] packed passive OCI 1.1 Volume (no b8g-lattice) -> %s\n", out_dir);
  printf("  blob: sha512:%.16s... (%ld bytes, %s)\n", hex, sz, oci_kind_str(blob_kind));
  return 0;
}

static int cmd_oci_build(const char *root, const char *src_path,
                         const char *mod_name, const char *out_dir) {
  /* 1. Prepare OCI 1.1 directory layout */
  char blobs_dir[640], sha_dir[640];
  holo_mkdir(out_dir);
  snprintf(blobs_dir, sizeof(blobs_dir), "%s%sblobs", out_dir, HOLO_SEP_STR);
  holo_mkdir(blobs_dir);
  snprintf(sha_dir, sizeof(sha_dir), "%s%ssha512", blobs_dir, HOLO_SEP_STR);
  holo_mkdir(sha_dir);

  /* 2. Compile component using self-hosted b8g-cc (lowering .mts -> C11 if needed) */
  bool is_mts = host_has_suffix(src_path, ".mts") || host_has_suffix(src_path, ".ts");
  bool is_cpp = host_has_suffix(src_path, ".cpp") || host_has_suffix(src_path, ".cc") ||
                host_has_suffix(src_path, ".cxx");
  char lowered_c[640] = {0};
  const char *compile_src = src_path;
  if (is_mts) {
    snprintf(lowered_c, sizeof(lowered_c), "%s%s.build-%s.c",
             out_dir, HOLO_SEP_STR, mod_name);
    if (!stealify_lower_mts_to_c11(src_path, mod_name, lowered_c)) {
      return 1;
    }
    compile_src = lowered_c;
  }
  const char *lib_ext =
#if defined(_WIN32)
      ".dll";
#else
      ".so";
#endif
  char tmp_lib[640];
  snprintf(tmp_lib, sizeof(tmp_lib), "%s%s.build-%s%s",
           out_dir, HOLO_SEP_STR, mod_name, lib_ext);

  char b8g_cc[640], cmd[2048];
  snprintf(b8g_cc, sizeof(b8g_cc), "%s%scompiler%sout%soci%sbin%sb8g-cc%s",
           root, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR,
           HOLO_SEP_STR, HOLO_EXE_EXT);

  const char *lang_flags = is_cpp
                               ? "--b8g-c++ --b8g-component -std=c++20 -fno-exceptions -fno-rtti"
                               : "--b8g-component -std=c11";
  snprintf(cmd, sizeof(cmd),
           HOLO_CMD_OPEN "\"%s\" %s -O2 -Wall -Wextra -Wpedantic -Werror "
           "-I\"%s%skernel\" -I\"%s%ssysroot%sinclude\" \"%s\" -o \"%s\"" HOLO_CMD_CLOSE,
           b8g_cc, lang_flags, root, HOLO_SEP_STR, root, HOLO_SEP_STR, HOLO_SEP_STR,
           compile_src, tmp_lib);

  int comp_rc = system(cmd);
  if (is_mts) remove(lowered_c);
  if (comp_rc != 0) {
    fprintf(stderr, "b8g-build: compilation failed for %s\n", src_path);
    return 1;
  }

  /* 3. Introspect binary to produce zero-drift interface.v1+json config */
  uint32_t abi_ver = 0;
  if (!inspect_record_library(tmp_lib, mod_name, &abi_ver)) {
    remove(tmp_lib);
    return 1;
  }

  char bin_hex[129] = {0};
  if (!sha512_file(tmp_lib, bin_hex)) {
    remove(tmp_lib);
    fprintf(stderr, "b8g-build: failed to hash compiled binary\n");
    return 1;
  }
  long bin_sz = oci_file_size(tmp_lib);

  char cfg_json[16384];
  size_t cfg_len = inspect_format_interface_json(mod_name, abi_ver, bin_hex,
                                                 cfg_json, sizeof(cfg_json));
  char cfg_hex[129] = {0};
  oci_sha512_mem(cfg_json, cfg_len, cfg_hex);

  /* 4. Store both blobs in blobs/sha512/ and clean up temp library */
  char bin_blob[768], cfg_blob[768];
  snprintf(bin_blob, sizeof(bin_blob), "%s%s%s", sha_dir, HOLO_SEP_STR, bin_hex);
  snprintf(cfg_blob, sizeof(cfg_blob), "%s%s%s", sha_dir, HOLO_SEP_STR, cfg_hex);
  if (!oci_copy_file(tmp_lib, bin_blob) || !oci_write_bytes(cfg_blob, cfg_json, cfg_len)) {
    remove(tmp_lib);
    fprintf(stderr, "b8g-build: failed writing OCI blobs\n");
    return 1;
  }
  remove(tmp_lib);

  /* Clean up MSVC sidecar .lib/.exp next to tmp_lib if present */
  char sidecar[640];
  snprintf(sidecar, sizeof(sidecar), "%s%s.build-%s.lib", out_dir, HOLO_SEP_STR, mod_name);
  remove(sidecar);
  snprintf(sidecar, sizeof(sidecar), "%s%s.build-%s.exp", out_dir, HOLO_SEP_STR, mod_name);
  remove(sidecar);

  /* 5. Write oci-layout, manifest.json, and index.json */
  char path[640];
  const char *layout = "{\"imageLayoutVersion\":\"1.0.0\"}\n";
  snprintf(path, sizeof(path), "%s%soci-layout", out_dir, HOLO_SEP_STR);
  oci_write_bytes(path, layout, strlen(layout));

  char manifest[4096];
  int mlen = snprintf(
      manifest, sizeof(manifest),
      "{\n"
      "  \"schemaVersion\": 2,\n"
      "  \"mediaType\": \"application/vnd.oci.image.manifest.v1+json\",\n"
      "  \"artifactType\": \"application/vnd.b8g.component.v3\",\n"
      "  \"config\": {\n"
      "    \"mediaType\": \"application/vnd.b8g.interface.v1+json\",\n"
      "    \"digest\": \"sha512:%s\",\n"
      "    \"size\": %llu,\n"
      "    \"annotations\": { \"app.b8g.kind\": \"txt\" }\n"
      "  },\n"
      "  \"layers\": [\n"
      "    {\n"
      "      \"mediaType\": \"application/vnd.b8g.component.v3\",\n"
      "      \"digest\": \"sha512:%s\",\n"
      "      \"size\": %ld,\n"
      "      \"annotations\": { \"app.b8g.kind\": \"exe\" }\n"
      "    }\n"
      "  ],\n"
      "  \"annotations\": {\n"
      "    \"app.b8g.interface.module\": \"%s\",\n"
      "    \"app.b8g.interface.abi_version\": \"%u\",\n"
      "    \"app.b8g.lattice.display\": \"headless\",\n"
      "    \"app.b8g.lattice.locality\": \"local-ram\",\n"
      "    \"app.b8g.lattice.persona\": \"consumer\"\n"
      "  }\n"
      "}\n",
      cfg_hex, (unsigned long long)cfg_len, bin_hex, bin_sz, mod_name, (unsigned)abi_ver);

  snprintf(path, sizeof(path), "%s%smanifest.json", out_dir, HOLO_SEP_STR);
  oci_write_bytes(path, manifest, (size_t)mlen);

  char man_hex[129] = {0};
  oci_sha512_mem(manifest, (size_t)mlen, man_hex);

  char index_json[1024];
  int ilen = snprintf(
      index_json, sizeof(index_json),
      "{\n"
      "  \"schemaVersion\": 2,\n"
      "  \"mediaType\": \"application/vnd.oci.image.index.v1+json\",\n"
      "  \"manifests\": [\n"
      "    {\n"
      "      \"mediaType\": \"application/vnd.oci.image.manifest.v1+json\",\n"
      "      \"digest\": \"sha512:%s\",\n"
      "      \"size\": %d,\n"
      "      \"annotations\": { \"app.b8g.interface.module\": \"%s\" }\n"
      "    }\n"
      "  ]\n"
      "}\n",
      man_hex, mlen, mod_name);

  snprintf(path, sizeof(path), "%s%sindex.json", out_dir, HOLO_SEP_STR);
  oci_write_bytes(path, index_json, (size_t)ilen);

  /* 6. Auto-emit runtime-agnostic <module>.mts right beside the OCI manifest */
  snprintf(path, sizeof(path), "%s%s%s.mts", out_dir, HOLO_SEP_STR, mod_name);
  FILE *mts_fp = fopen(path, "wb");
  if (mts_fp != NULL) {
    fprint_inspect_mts(mts_fp, mod_name, bin_hex);
    fclose(mts_fp);
  }

  printf("[b8g-build] built OCI 1.1 component '%s' -> %s\n", mod_name, out_dir);
  printf("  binary:    sha512:%.16s... (%ld bytes)\n", bin_hex, bin_sz);
  printf("  interface: sha512:%.16s... (%llu bytes)\n", cfg_hex, (unsigned long long)cfg_len);
  printf("  mts:       %s\n", path);
  return 0;
}

