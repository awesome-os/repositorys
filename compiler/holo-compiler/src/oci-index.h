/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/oci-index.h - Minimal oci-index.json reader, LLVM discovery & OCI CAS bootstrap.
 *
 * Covers `oci_layer_t`, `oci_manifest_t`, `extract_json_str`, `load_oci_index`,
 * `resolve_llvm_bin`, file/directory staging helpers, `cmd_check`, `cmd_pack_oci`,
 * and `cmd_bootstrap`.
 */
#pragma once

#include "../../src/host-util.h"
#include "sha512.h"

#include <sys/stat.h>

static const char HOLO_SEP_STR[] = HOST_SEP_STR;

static inline bool holo_exists(const char *p) { return host_exists(p); }

#if defined(_WIN32)
static const char HOLO_DEFAULT_LLVM_BIN[] = "C:\\Program Files\\LLVM-22.1.8\\bin";
static const char HOLO_EXE_EXT[] = ".exe";
static inline int holo_mkdir(const char *p) { return _mkdir(p); }
static inline FILE *holo_popen(const char *cmd, const char *mode) { return _popen(cmd, mode); }
static inline int holo_pclose(FILE *stream) { return _pclose(stream); }
static inline bool holo_hardlink(const char *dst, const char *src) {
  return CreateHardLinkA(dst, src, NULL) != 0;
}
#define HOLO_CMD_OPEN  "\""
#define HOLO_CMD_CLOSE "\""
#else
#include <dirent.h>
static const char HOLO_DEFAULT_LLVM_BIN[] = "/usr/bin";
static const char HOLO_EXE_EXT[] = "";
static inline int holo_mkdir(const char *p) { return mkdir(p, 0755); }
static inline FILE *holo_popen(const char *cmd, const char *mode) { return popen(cmd, mode); }
static inline int holo_pclose(FILE *stream) { return pclose(stream); }
static inline bool holo_hardlink(const char *dst, const char *src) {
  return link(src, dst) == 0;
}
#define HOLO_CMD_OPEN  ""
#define HOLO_CMD_CLOSE ""
#endif

typedef struct oci_layer {
  char sha512[129];
  char rep_tool[64];
  char projects_as[192];
} oci_layer_t;

typedef struct oci_manifest {
  char version[32];
  char revision[64];
  oci_layer_t layers[16];
  int layer_count;
} oci_manifest_t;

static bool extract_json_str(const char *hay, const char *key, char *out, size_t cap) {
  char pat[128];
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  const char *p = strstr(hay, pat);
  if (p == NULL) return false;
  p = strchr(p + strlen(pat), ':');
  if (p == NULL) return false;
  p = strchr(p, '"');
  if (p == NULL) return false;
  ++p;
  const char *end = strchr(p, '"');
  if (end == NULL) return false;
  size_t len = (size_t)(end - p);
  if (len >= cap) len = cap - 1u;
  memcpy(out, p, len);
  out[len] = '\0';
  return true;
}

static bool load_oci_index(const char *path, oci_manifest_t *m) {
  FILE *f = fopen(path, "rb");
  if (f == NULL) return false;
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (sz <= 0 || sz > 2 * 1024 * 1024) { fclose(f); return false; }
  char *text = (char *)malloc((size_t)sz + 1u);
  if (text == NULL) { fclose(f); return false; }
  size_t rd = fread(text, 1u, (size_t)sz, f);
  text[rd] = '\0';
  fclose(f);

  memset(m, 0, sizeof(*m));
  extract_json_str(text, "org.opencontainers.image.version", m->version, sizeof(m->version));
  extract_json_str(text, "org.opencontainers.image.revision", m->revision, sizeof(m->revision));

  const char *cursor = strstr(text, "\"layers\"");
  while (cursor != NULL && m->layer_count < 16) {
    const char *dig = strstr(cursor, "\"digest\"");
    if (dig == NULL) break;
    char full_dig[160] = {0};
    if (!extract_json_str(dig, "digest", full_dig, sizeof(full_dig))) break;
    if (strncmp(full_dig, "sha512:", 7) == 0) {
      oci_layer_t *L = &m->layers[m->layer_count];
      snprintf(L->sha512, sizeof(L->sha512), "%s", full_dig + 7);
      if (extract_json_str(dig, "app.b8g.projects_as", L->projects_as, sizeof(L->projects_as))) {
        const char *comma = strchr(L->projects_as, ',');
        size_t rlen = comma ? (size_t)(comma - L->projects_as) : strlen(L->projects_as);
        if (rlen >= sizeof(L->rep_tool)) rlen = sizeof(L->rep_tool) - 1u;
        memcpy(L->rep_tool, L->projects_as, rlen);
        L->rep_tool[rlen] = '\0';
      }
      m->layer_count++;
    }
    cursor = dig + 8;
  }
  free(text);
  return m->layer_count > 0;
}

static void resolve_llvm_bin(char *buf, size_t cap, const char *root, bool allow_local_oci) {
  const char *env = getenv("HOLO_LLVM_BIN");
  if (env != NULL && env[0] != '\0') {
    snprintf(buf, cap, "%s", env);
    return;
  }
  if (allow_local_oci) {
    char probe[640];
    snprintf(probe, sizeof(probe), "%s%scompiler%sout%soci%sbin%sclang%s",
             root, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_EXE_EXT);
    if (holo_exists(probe)) {
      snprintf(buf, cap, "%s%scompiler%sout%soci%sbin",
               root, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR);
      return;
    }
  }
  snprintf(buf, cap, "%s", HOLO_DEFAULT_LLVM_BIN);
}

static bool copy_file(const char *src, const char *dst) {
  FILE *in = fopen(src, "rb");
  if (in == NULL) return false;
  FILE *out = fopen(dst, "wb");
  if (out == NULL) { fclose(in); return false; }
  uint8_t *buf = (uint8_t *)malloc(65536u);
  if (buf == NULL) { fclose(in); fclose(out); return false; }
  size_t n;
  while ((n = fread(buf, 1u, 65536u, in)) > 0u) {
    if (fwrite(buf, 1u, n, out) != n) { free(buf); fclose(in); fclose(out); return false; }
  }
  free(buf);
  fclose(in);
  fclose(out);
  return true;
}

static int copy_dir_files(const char *src_dir, const char *dst_dir) {
  int copied = 0;
  holo_mkdir(dst_dir);
#if defined(_WIN32)
  char pattern[768], src[768], dst[768];
  snprintf(pattern, sizeof(pattern), "%s\\*", src_dir);
  WIN32_FIND_DATAA fd;
  HANDLE h = FindFirstFileA(pattern, &fd);
  if (h == INVALID_HANDLE_VALUE) return 0;
  do {
    if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) continue;
    snprintf(src, sizeof(src), "%s\\%s", src_dir, fd.cFileName);
    snprintf(dst, sizeof(dst), "%s\\%s", dst_dir, fd.cFileName);
    if (holo_exists(dst) || copy_file(src, dst)) copied++;
  } while (FindNextFileA(h, &fd));
  FindClose(h);
#else
  DIR *d = opendir(src_dir);
  if (d == NULL) return 0;
  struct dirent *ent;
  char src[768], dst[768];
  while ((ent = readdir(d)) != NULL) {
    if (ent->d_name[0] == '.') continue;
    snprintf(src, sizeof(src), "%s/%s", src_dir, ent->d_name);
    snprintf(dst, sizeof(dst), "%s/%s", dst_dir, ent->d_name);
    struct stat st;
    if (stat(src, &st) == 0 && S_ISREG(st.st_mode)) {
      if (holo_exists(dst) || copy_file(src, dst)) copied++;
    }
  }
  closedir(d);
#endif
  return copied;
}

static int cmd_check(const oci_manifest_t *m, const char *llvm_bin, bool verify_cas) {
  char cmd[768];
  snprintf(cmd, sizeof(cmd), "\"%s%sclang%s\" --version", llvm_bin, HOLO_SEP_STR, HOLO_EXE_EXT);
  FILE *p = holo_popen(cmd, "r");
  if (p == NULL) { fprintf(stderr, "holo-compiler: failed to run clang\n"); return 1; }
  char line[512] = {0};
  if (fgets(line, (int)sizeof(line), p) == NULL) line[0] = '\0';
  holo_pclose(p);
  line[strcspn(line, "\r\n")] = '\0';

  if (m->revision[0] != '\0' && strstr(line, m->revision) == NULL) {
    fprintf(stderr, "holo-compiler: commit mismatch! expected %s, got: %s\n", m->revision, line);
    return 1;
  }
  printf("holo-compiler: llvm-%s commit=%.12s bin=%s\n", m->version, m->revision, llvm_bin);
  printf("  clang:   %s\n", line);

  int verified = 0;
  for (int i = 0; i < m->layer_count; ++i) {
    char exe[640];
    snprintf(exe, sizeof(exe), "%s%s%s%s", llvm_bin, HOLO_SEP_STR, m->layers[i].rep_tool, HOLO_EXE_EXT);
    if (!holo_exists(exe)) {
      fprintf(stderr, "holo-compiler: missing %s\n", exe);
      return 1;
    }
    if (verify_cas) {
      char actual[129];
      if (!sha512_file(exe, actual) || strcmp(actual, m->layers[i].sha512) != 0) {
        fprintf(stderr, "holo-compiler: SHA-512 mismatch for %s\n", m->layers[i].rep_tool);
        return 1;
      }
      verified++;
    }
  }
  if (verify_cas) {
    printf("  cas-v11: %d/%d unique SHA-512 multicall blobs verified\n", verified, m->layer_count);
  } else {
    printf("  blobs:   %d/%d present (pass --verify-cas to check SHA-512)\n", m->layer_count, m->layer_count);
  }
  return 0;
}

static int cmd_pack_oci(const oci_manifest_t *m, const char *idx_path,
                        const char *llvm_bin, const char *out_dir) {
  char p1[640], p2[640], dst[768], src[640];
  holo_mkdir(out_dir);
  snprintf(p1, sizeof(p1), "%s%sblobs", out_dir, HOLO_SEP_STR);
  holo_mkdir(p1);
  snprintf(p2, sizeof(p2), "%s%ssha512", p1, HOLO_SEP_STR);
  holo_mkdir(p2);

  snprintf(dst, sizeof(dst), "%s%soci-layout", out_dir, HOLO_SEP_STR);
  FILE *lf = fopen(dst, "wb");
  if (lf == NULL) return 1;
  fputs("{\"imageLayoutVersion\":\"1.0.0\"}", lf);
  fclose(lf);

  snprintf(dst, sizeof(dst), "%s%sindex.json", out_dir, HOLO_SEP_STR);
  if (!copy_file(idx_path, dst)) return 1;

  for (int i = 0; i < m->layer_count; ++i) {
    snprintf(src, sizeof(src), "%s%s%s%s", llvm_bin, HOLO_SEP_STR, m->layers[i].rep_tool, HOLO_EXE_EXT);
    snprintf(dst, sizeof(dst), "%s%s%s", p2, HOLO_SEP_STR, m->layers[i].sha512);
    if (!holo_exists(dst) && !copy_file(src, dst)) {
      fprintf(stderr, "holo-compiler: failed packing %s\n", m->layers[i].rep_tool);
      return 1;
    }
  }
  printf("holo-compiler: packed OCI 1.1 store (%d blobs) -> %s\n", m->layer_count, out_dir);
  return 0;
}

static int cmd_bootstrap(const oci_manifest_t *m, const char *root,
                         const char *idx_path, const char *seed_bin,
                         const char *out_dir) {
  /* 1. Verify seed LLVM commit + all 7 SHA-512 blobs before copying anything. */
  if (cmd_check(m, seed_bin, true) != 0) return 1;

  /* 2. Pack deduplicated OCI 1.1 store (`oci-layout`, `index.json`, `blobs/sha512/`). */
  if (cmd_pack_oci(m, idx_path, seed_bin, out_dir) != 0) return 1;

  /* 2b. Copy clang freestanding builtin headers (`../lib/clang/<major>/include`). */
  char major[16] = "22";
  const char *dot = strchr(m->version, '.');
  if (dot != NULL && (size_t)(dot - m->version) < sizeof(major)) {
    memcpy(major, m->version, (size_t)(dot - m->version));
    major[dot - m->version] = '\0';
  }
  char src_inc[768], dst_lib[640], dst_clang[640], dst_ver[640], dst_inc[768];
  snprintf(src_inc, sizeof(src_inc), "%s%s..%slib%sclang%s%s%sinclude",
           seed_bin, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, major, HOLO_SEP_STR);
  snprintf(dst_lib, sizeof(dst_lib), "%s%slib", out_dir, HOLO_SEP_STR);
  snprintf(dst_clang, sizeof(dst_clang), "%s%sclang", dst_lib, HOLO_SEP_STR);
  snprintf(dst_ver, sizeof(dst_ver), "%s%s%s", dst_clang, HOLO_SEP_STR, major);
  snprintf(dst_inc, sizeof(dst_inc), "%s%sinclude", dst_ver, HOLO_SEP_STR);
  holo_mkdir(dst_lib);
  holo_mkdir(dst_clang);
  holo_mkdir(dst_ver);
  int hdrs_copied = copy_dir_files(src_inc, dst_inc);
  printf("holo-compiler: staged %d clang builtin headers -> %s\n", hdrs_copied, dst_inc);

  /* 3. Project 1:1 legacy bin/ via zero-copy hardlinks straight from blobs/sha512/. */
  char bin_dir[640], blob_path[768], alias_path[768];
  snprintf(bin_dir, sizeof(bin_dir), "%s%sbin", out_dir, HOLO_SEP_STR);
  holo_mkdir(bin_dir);
  int projected = 0;
  for (int i = 0; i < m->layer_count; ++i) {
    snprintf(blob_path, sizeof(blob_path), "%s%sblobs%ssha512%s%s",
             out_dir, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, m->layers[i].sha512);
    char copy_list[192];
    snprintf(copy_list, sizeof(copy_list), "%s", m->layers[i].projects_as);
    char *tok = strtok(copy_list, ",");
    while (tok != NULL) {
      snprintf(alias_path, sizeof(alias_path), "%s%s%s%s", bin_dir, HOLO_SEP_STR, tok, HOLO_EXE_EXT);
      if (!holo_exists(alias_path)) {
        if (!holo_hardlink(alias_path, blob_path) && !copy_file(blob_path, alias_path)) {
          fprintf(stderr, "holo-compiler: failed projecting %s\n", alias_path);
          return 1;
        }
      }
      projected++;
      tok = strtok(NULL, ",");
    }
  }

  /* 4. Self-host: compile b8g-cc and holo-compiler using the NEW local OCI bin/clang! */
  char cmd[1536], out_cc[640], out_holo[640];
  snprintf(out_cc, sizeof(out_cc), "%s%sb8g-cc%s", bin_dir, HOLO_SEP_STR, HOLO_EXE_EXT);
  snprintf(out_holo, sizeof(out_holo), "%s%sholo-compiler%s", bin_dir, HOLO_SEP_STR, HOLO_EXE_EXT);

  snprintf(cmd, sizeof(cmd),
           HOLO_CMD_OPEN "\"%s%sclang%s\" -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror "
           "\"%s%scompiler%sb8g-cc%sb8g-cc.c\" -o \"%s\"" HOLO_CMD_CLOSE,
           bin_dir, HOLO_SEP_STR, HOLO_EXE_EXT,
           root, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, out_cc);
  if (system(cmd) != 0) { fprintf(stderr, "holo-compiler: self-host b8g-cc failed\n"); return 1; }

  snprintf(cmd, sizeof(cmd),
           HOLO_CMD_OPEN "\"%s%sclang%s\" -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror "
           "\"%s%scompiler%sholo-compiler%sholo-compiler.c\" -o \"%s\"" HOLO_CMD_CLOSE,
           bin_dir, HOLO_SEP_STR, HOLO_EXE_EXT,
           root, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, out_holo);
  if (system(cmd) != 0) { fprintf(stderr, "holo-compiler: self-host holo-compiler failed\n"); return 1; }

  /* 5. Write auditable bootstrap provenance receipt. */
  char idx_sha[129], cc_sha[129], holo_sha[129], receipt_path[640];
  if (!sha512_file(idx_path, idx_sha) || !sha512_file(out_cc, cc_sha) ||
      !sha512_file(out_holo, holo_sha)) {
    return 1;
  }
  snprintf(receipt_path, sizeof(receipt_path), "%s%saudit-receipt.json", out_dir, HOLO_SEP_STR);
  FILE *rf = fopen(receipt_path, "wb");
  if (rf == NULL) return 1;
  fprintf(rf, "{\n");
  fprintf(rf, "  \"schema\": \"holo-bootstrap-audit.v1\",\n");
  fprintf(rf, "  \"upstream_version\": \"%s\",\n", m->version);
  fprintf(rf, "  \"upstream_commit\": \"%s\",\n", m->revision);
  fprintf(rf, "  \"oci_index_sha512\": \"sha512:%s\",\n", idx_sha);
  fprintf(rf, "  \"unique_cas_blobs\": %d,\n", m->layer_count);
  fprintf(rf, "  \"projected_legacy_tools\": %d,\n", projected);
  fprintf(rf, "  \"self_hosted\": {\n");
  fprintf(rf, "    \"b8g_cc_sha512\": \"sha512:%s\",\n", cc_sha);
  fprintf(rf, "    \"holo_compiler_sha512\": \"sha512:%s\"\n", holo_sha);
  fprintf(rf, "  }\n");
  fprintf(rf, "}\n");
  fclose(rf);

  printf("holo-compiler: bootstrapped self-hosted OCI CAS -> %s (%d tools hardlinked, receipt written)\n",
         out_dir, projected);
  return 0;
}

