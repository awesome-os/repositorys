/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * holo-compiler.c - Native C11 Holo Compiler & OCI 1.1 CAS Tool.
 *
 * Zero PowerShell, zero Node, zero Zig, zero OpenSSL. Compiles cleanly with
 * plain LLVM clang (`-std=c11 -O2 -Wall -Wextra -Wpedantic -Werror`) and uses
 * `oci-index.json` as the single source of truth.
 *
 * Commands:
 *   holo-compiler check [--verify-cas]
 *   holo-compiler pack-oci <out-dir>
 *   holo-compiler gate <file.c> [--target=<triple>] [--freestanding]
 */
#if defined(_WIN32) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <io.h>
#include <sys/stat.h>
#define HOLO_DEFAULT_LLVM_BIN "C:\\Program Files\\LLVM-22.1.8\\bin"
#define HOLO_SEP '\\'
#define HOLO_SEP_STR "\\"
#define HOLO_EXE_EXT ".exe"
#define holo_getcwd _getcwd
#define holo_mkdir(p) _mkdir(p)
#define holo_popen _popen
#define holo_pclose _pclose
#define holo_exists(p) (_access((p), 0) == 0)
#define holo_hardlink(dst, src) (CreateHardLinkA((dst), (src), NULL) != 0)
#define HOLO_CMD_OPEN  "\""
#define HOLO_CMD_CLOSE "\""
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#define HOLO_DEFAULT_LLVM_BIN "/usr/bin"
#define HOLO_SEP '/'
#define HOLO_SEP_STR "/"
#define HOLO_EXE_EXT ""
#define holo_getcwd getcwd
#define holo_mkdir(p) mkdir((p), 0755)
#define holo_popen popen
#define holo_pclose pclose
#define holo_exists(p) (access((p), F_OK) == 0)
#define holo_hardlink(dst, src) (link((src), (dst)) == 0)
#define HOLO_CMD_OPEN  ""
#define HOLO_CMD_CLOSE ""
#endif

/* ========================================================================== */
/* 1. Self-contained FIPS 180-4 SHA-512 (zero external crypto dependencies)   */
/* ========================================================================== */

typedef struct sha512_ctx {
  uint64_t h[8];
  uint64_t lo, hi;
  uint8_t buf[128];
  size_t idx;
} sha512_ctx_t;

static const uint64_t kSha512K[80] = {
    0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL,
    0x3956c25bf348b538ULL, 0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL,
    0xd807aa98a3030242ULL, 0x12835b0145706fbeULL, 0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL,
    0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL, 0xc19bf174cf692694ULL,
    0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL,
    0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL,
    0x983e5152ee66dfabULL, 0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL,
    0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL, 0x06ca6351e003826fULL, 0x142929670a0e6e70ULL,
    0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL, 0x53380d139d95b3dfULL,
    0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL,
    0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL,
    0xd192e819d6ef5218ULL, 0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL,
    0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL, 0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL,
    0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL, 0x682e6ff3d6b2b8a3ULL,
    0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
    0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL,
    0xca273eceea26619cULL, 0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL,
    0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL, 0x113f9804bef90daeULL, 0x1b710b35131c471bULL,
    0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL, 0x431d67c49c100d4cULL,
    0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL
};

static inline uint64_t rotr64(uint64_t x, unsigned n) { return (x >> n) | (x << (64u - n)); }

static void sha512_block(sha512_ctx_t *c, const uint8_t b[128]) {
  uint64_t w[80];
  for (int i = 0; i < 16; ++i) {
    w[i] = ((uint64_t)b[i * 8 + 0] << 56) | ((uint64_t)b[i * 8 + 1] << 48) |
           ((uint64_t)b[i * 8 + 2] << 40) | ((uint64_t)b[i * 8 + 3] << 32) |
           ((uint64_t)b[i * 8 + 4] << 24) | ((uint64_t)b[i * 8 + 5] << 16) |
           ((uint64_t)b[i * 8 + 6] << 8)  | ((uint64_t)b[i * 8 + 7]);
  }
  for (int i = 16; i < 80; ++i) {
    uint64_t s0 = rotr64(w[i - 15], 1) ^ rotr64(w[i - 15], 8) ^ (w[i - 15] >> 7);
    uint64_t s1 = rotr64(w[i - 2], 19) ^ rotr64(w[i - 2], 61) ^ (w[i - 2] >> 6);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  uint64_t a = c->h[0], g0 = c->h[1], c0 = c->h[2], d = c->h[3];
  uint64_t e = c->h[4], f = c->h[5], g = c->h[6], h = c->h[7];
  for (int i = 0; i < 80; ++i) {
    uint64_t S1 = rotr64(e, 14) ^ rotr64(e, 18) ^ rotr64(e, 41);
    uint64_t ch = (e & f) ^ ((~e) & g);
    uint64_t t1 = h + S1 + ch + kSha512K[i] + w[i];
    uint64_t S0 = rotr64(a, 28) ^ rotr64(a, 34) ^ rotr64(a, 39);
    uint64_t maj = (a & g0) ^ (a & c0) ^ (g0 & c0);
    uint64_t t2 = S0 + maj;
    h = g; g = f; f = e; e = d + t1;
    d = c0; c0 = g0; g0 = a; a = t1 + t2;
  }
  c->h[0] += a; c->h[1] += g0; c->h[2] += c0; c->h[3] += d;
  c->h[4] += e; c->h[5] += f;  c->h[6] += g;  c->h[7] += h;
}

static void sha512_init(sha512_ctx_t *c) {
  c->h[0] = 0x6a09e667f3bcc908ULL; c->h[1] = 0xbb67ae8584caa73bULL;
  c->h[2] = 0x3c6ef372fe94f82bULL; c->h[3] = 0xa54ff53a5f1d36f1ULL;
  c->h[4] = 0x510e527fade682d1ULL; c->h[5] = 0x9b05688c2b3e6c1fULL;
  c->h[6] = 0x1f83d9abfb41bd6bULL; c->h[7] = 0x5be0cd19137e2179ULL;
  c->lo = 0; c->hi = 0; c->idx = 0;
}

static void sha512_update(sha512_ctx_t *c, const uint8_t *data, size_t len) {
  uint64_t bits = (uint64_t)len << 3;
  if (c->lo + bits < c->lo) c->hi += 1u;
  c->lo += bits;
  c->hi += (uint64_t)len >> 61;
  while (len > 0u) {
    size_t take = 128u - c->idx;
    if (take > len) take = len;
    memcpy(c->buf + c->idx, data, take);
    c->idx += take;
    data += take;
    len -= take;
    if (c->idx == 128u) {
      sha512_block(c, c->buf);
      c->idx = 0u;
    }
  }
}

static void sha512_final_hex(sha512_ctx_t *c, char out_hex[129]) {
  c->buf[c->idx++] = 0x80u;
  if (c->idx > 112u) {
    memset(c->buf + c->idx, 0, 128u - c->idx);
    sha512_block(c, c->buf);
    c->idx = 0u;
  }
  memset(c->buf + c->idx, 0, 112u - c->idx);
  for (int i = 0; i < 8; ++i) {
    c->buf[112 + i] = (uint8_t)(c->hi >> (56 - i * 8));
    c->buf[120 + i] = (uint8_t)(c->lo >> (56 - i * 8));
  }
  sha512_block(c, c->buf);
  static const char hex[] = "0123456789abcdef";
  for (int i = 0; i < 8; ++i) {
    for (int j = 0; j < 16; ++j) {
      out_hex[i * 16 + j] = hex[(c->h[i] >> (60 - j * 4)) & 0xFu];
    }
  }
  out_hex[128] = '\0';
}

static bool sha512_file(const char *path, char out_hex[129]) {
  FILE *f = fopen(path, "rb");
  if (f == NULL) return false;
  sha512_ctx_t ctx;
  sha512_init(&ctx);
  uint8_t *buf = (uint8_t *)malloc(65536u);
  if (buf == NULL) { fclose(f); return false; }
  size_t n;
  while ((n = fread(buf, 1u, 65536u, f)) > 0u) {
    sha512_update(&ctx, buf, n);
  }
  free(buf);
  fclose(f);
  sha512_final_hex(&ctx, out_hex);
  return true;
}

/* ========================================================================== */
/* 2. Minimal oci-index.json reader & repo/LLVM discovery                     */
/* ========================================================================== */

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

static bool walk_up_for_root(const char *start_dir, char *buf, size_t cap) {
  char cur[512];
  snprintf(cur, sizeof(cur), "%s", start_dir);
  char probe[600];
  for (;;) {
    snprintf(probe, sizeof(probe), "%s%skernel%sb8g-abi.h", cur, HOLO_SEP_STR, HOLO_SEP_STR);
    if (holo_exists(probe)) { snprintf(buf, cap, "%s", cur); return true; }
    char *slash = strrchr(cur, HOLO_SEP);
#if defined(_WIN32)
    char *fslash = strrchr(cur, '/');
    if (fslash > slash) slash = fslash;
#endif
    if (slash == NULL || slash == cur || (slash - cur == 2 && cur[1] == ':')) {
      return false;
    }
    *slash = '\0';
  }
}

static void discover_root(char *buf, size_t cap) {
  const char *env_root = getenv("HOLO_B8G_ROOT");
  if (env_root != NULL && env_root[0] != '\0') {
    snprintf(buf, cap, "%s", env_root);
    return;
  }
  char cur[512];
  if (holo_getcwd(cur, (int)sizeof(cur)) != NULL && walk_up_for_root(cur, buf, cap)) {
    return;
  }
#if defined(_WIN32)
  if (GetModuleFileNameA(NULL, cur, (DWORD)sizeof(cur)) > 0 &&
      walk_up_for_root(cur, buf, cap)) {
    return;
  }
#endif
  snprintf(buf, cap, ".");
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

/* ========================================================================== */
/* 3. Commands: check, pack-oci, gate                                         */
/* ========================================================================== */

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

static bool hash_pipe_cmd(const char *cmd, bool normalize_ast, char out_hex[129]) {
  FILE *p = holo_popen(cmd, "r");
  if (p == NULL) return false;
  sha512_ctx_t ctx;
  sha512_init(&ctx);
  char line[4096];
  while (fgets(line, (int)sizeof(line), p) != NULL) {
    if (normalize_ast) {
      /* Skip volatile AST pointer ids and source file/line/col metadata lines. */
      if (strstr(line, "\"id\":") || strstr(line, "\"file\":") ||
          strstr(line, "\"offset\":") || strstr(line, "\"line\":") ||
          strstr(line, "\"col\":") || strstr(line, "\"tokLen\":")) {
        continue;
      }
    }
    sha512_update(&ctx, (const uint8_t *)line, strlen(line));
  }
  int rc = holo_pclose(p);
  if (rc != 0) return false;
  sha512_final_hex(&ctx, out_hex);
  return true;
}

static int cmd_gate(const char *root, const char *llvm_bin, const char *src_file,
                    const char *target, bool freestanding) {
  char abi_hex[129], ast_hex[129], impl_hex[129];
  char cmd[1536];
  const char *fs_flag = freestanding ? " -ffreestanding" : "";
  const char *rv_flag = (freestanding && strncmp(target, "riscv64", 7) == 0) ? " -mcmodel=medany" : "";

  /* Gate 1: ABI record-layout hash */
  snprintf(cmd, sizeof(cmd),
           HOLO_CMD_OPEN "\"%s%sclang%s\" --target=%s%s%s -std=c11 -I\"%s%skernel\" -I\"%s%ssysroot%sinclude\" "
           "-fsyntax-only -Xclang -fdump-record-layouts \"%s\"" HOLO_CMD_CLOSE,
           llvm_bin, HOLO_SEP_STR, HOLO_EXE_EXT, target, fs_flag, rv_flag,
           root, HOLO_SEP_STR, root, HOLO_SEP_STR, HOLO_SEP_STR, src_file);
  if (!hash_pipe_cmd(cmd, false, abi_hex)) {
    fprintf(stderr, "holo-compiler: Gate 1 (abi_hash) failed\n");
    return 1;
  }

  /* Gate 2: Normalized semantic AST hash */
  snprintf(cmd, sizeof(cmd),
           HOLO_CMD_OPEN "\"%s%sclang%s\" --target=%s%s%s -std=c11 -I\"%s%skernel\" -I\"%s%ssysroot%sinclude\" "
           "-fsyntax-only -Xclang -ast-dump=json \"%s\"" HOLO_CMD_CLOSE,
           llvm_bin, HOLO_SEP_STR, HOLO_EXE_EXT, target, fs_flag, rv_flag,
           root, HOLO_SEP_STR, root, HOLO_SEP_STR, HOLO_SEP_STR, src_file);
  if (!hash_pipe_cmd(cmd, true, ast_hex)) {
    fprintf(stderr, "holo-compiler: Gate 2 (ast_hash) failed\n");
    return 1;
  }

  /* Gate 3: Compiled -O2 object SHA-512 */
  char tmp_obj[512];
#if defined(_WIN32)
  const char *tmp = getenv("TEMP");
  if (tmp == NULL) tmp = ".";
  snprintf(tmp_obj, sizeof(tmp_obj), "%s\\holo-gate-tmp.o", tmp);
#else
  snprintf(tmp_obj, sizeof(tmp_obj), "/tmp/holo-gate-tmp.o");
#endif
  snprintf(cmd, sizeof(cmd),
           HOLO_CMD_OPEN "\"%s%sclang%s\" --target=%s%s%s -std=c11 -O2 -I\"%s%skernel\" -I\"%s%ssysroot%sinclude\" "
           "-c \"%s\" -o \"%s\"" HOLO_CMD_CLOSE,
           llvm_bin, HOLO_SEP_STR, HOLO_EXE_EXT, target, fs_flag, rv_flag,
           root, HOLO_SEP_STR, root, HOLO_SEP_STR, HOLO_SEP_STR, src_file, tmp_obj);
  if (system(cmd) != 0 || !sha512_file(tmp_obj, impl_hex)) {
    remove(tmp_obj);
    fprintf(stderr, "holo-compiler: Gate 3 (impl_hash) failed\n");
    return 1;
  }
  remove(tmp_obj);

  printf("{\n");
  printf("  \"source\": \"%s\",\n", src_file);
  printf("  \"target\": \"%s\",\n", target);
  printf("  \"annotations\": {\n");
  printf("    \"app.b8g.gate.abi_hash\": \"sha512:%s\",\n", abi_hex);
  printf("    \"app.b8g.gate.ast_hash\": \"sha512:%s\",\n", ast_hex);
  printf("    \"app.b8g.gate.impl_hash\": \"sha512:%s\"\n", impl_hex);
  printf("  }\n");
  printf("}\n");
  return 0;
}

#include "src/inspect-component.h"
#include "src/oci-build.h"
#include "src/oci-run.h"

static const char *holo_basename(const char *p) {
  const char *s1 = strrchr(p, '/');
  const char *s2 = strrchr(p, '\\');
  const char *b = (s1 > s2) ? s1 : s2;
  return b ? b + 1 : p;
}

static int dispatch_build_args(const char *root, int argc, char **argv, int start) {
  const char *src = NULL, *mod = NULL, *out = NULL;
  bool is_volume = false;
  for (int i = start; i < argc; ++i) {
    if (strcmp(argv[i], "--volume") == 0) is_volume = true;
    else if (strncmp(argv[i], "--module=", 9) == 0) mod = argv[i] + 9;
    else if (strncmp(argv[i], "--out=", 6) == 0) out = argv[i] + 6;
    else if (!src) src = argv[i];
  }
  if (is_volume) {
    if (!src || !out) {
      fprintf(stderr, "usage: holo-build --volume <file> --out=<oci-dir>\n");
      return 1;
    }
    return cmd_oci_build_volume(src, out);
  }
  if (!src || !mod || !out) {
    fprintf(stderr, "usage: holo-build <src.c|src.cpp|src.mts> --module=<name> --out=<oci-dir>\n");
    return 1;
  }
  return cmd_oci_build(root, src, mod, out);
}

static inspect_fmt_t parse_inspect_fmt(int argc, char **argv, int start) {
  for (int i = start; i < argc; ++i) {
    if (strcmp(argv[i], "--mts") == 0) return INSPECT_FMT_MTS;
    if (strcmp(argv[i], "--ts") == 0) return INSPECT_FMT_TS;
  }
  return INSPECT_FMT_JSON;
}

int main(int argc, char **argv) {
  char root[512], idx_path[640], llvm_bin[640];
  discover_root(root, sizeof(root));

  /* Multicall argv[0] dispatch: holo-build, holo-run, holo-inspect */
  const char *prog = (argc > 0 && argv[0]) ? holo_basename(argv[0]) : "holo-compiler";
  if (strncmp(prog, "holo-build", 10) == 0) {
    return dispatch_build_args(root, argc, argv, 1);
  }
  if (strncmp(prog, "holo-run", 8) == 0) {
    if (argc < 3) {
      fprintf(stderr, "usage: holo-run <oci-dir> <method> [args...]\n");
      return 1;
    }
    return cmd_oci_run(argv[1], argv[2], argc - 3, argv + 3);
  }
  if (strncmp(prog, "holo-inspect", 12) == 0) {
    if (argc < 2) {
      fprintf(stderr, "usage: holo-inspect <oci-dir | lib> [module] [--ts|--mts]\n");
      return 1;
    }
    const char *mod = (argc >= 3 && argv[2][0] != '-') ? argv[2] : NULL;
    return cmd_inspect_component(argv[1], mod, parse_inspect_fmt(argc, argv, 2));
  }

  if (argc < 2) {
    printf("usage: holo-compiler <bootstrap [dir] | check [--verify-cas] | pack-oci <dir> | gate <file.c> | build <src> --module=M --out=D | inspect <oci|lib> [M] [--ts|--mts] | run <oci> <method> [args...]>\n");
    return 1;
  }
  if (strcmp(argv[1], "build") == 0) {
    return dispatch_build_args(root, argc, argv, 2);
  }
  if (strcmp(argv[1], "run") == 0) {
    if (argc < 4) {
      fprintf(stderr, "usage: holo-compiler run <oci-dir> <method> [args...]\n");
      return 1;
    }
    return cmd_oci_run(argv[2], argv[3], argc - 4, argv + 4);
  }
  if (strcmp(argv[1], "inspect") == 0) {
    if (argc < 3) {
      fprintf(stderr, "usage: holo-compiler inspect <oci-dir | lib> [module] [--ts|--mts]\n");
      return 1;
    }
    const char *mod = (argc >= 4 && argv[3][0] != '-') ? argv[3] : NULL;
    return cmd_inspect_component(argv[2], mod, parse_inspect_fmt(argc, argv, 3));
  }

  snprintf(idx_path, sizeof(idx_path), "%s%scompiler%sholo-compiler%soci-index.json",
           root, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR);
  bool is_bootstrap = (strcmp(argv[1], "bootstrap") == 0);
  resolve_llvm_bin(llvm_bin, sizeof(llvm_bin), root, !is_bootstrap);

  if (strcmp(argv[1], "gate") == 0) {
    if (argc < 3) { fprintf(stderr, "holo-compiler gate: missing <file.c>\n"); return 1; }
    const char *target = "x86_64-windows-msvc";
    bool fs = false;
    for (int i = 3; i < argc; ++i) {
      if (strncmp(argv[i], "--target=", 9) == 0) target = argv[i] + 9;
      else if (strcmp(argv[i], "--freestanding") == 0) fs = true;
    }
    return cmd_gate(root, llvm_bin, argv[2], target, fs);
  }

  oci_manifest_t m;
  if (!load_oci_index(idx_path, &m)) {
    fprintf(stderr, "holo-compiler: failed to load %s\n", idx_path);
    return 1;
  }

  if (is_bootstrap) {
    char def_out[640];
    snprintf(def_out, sizeof(def_out), "%s%scompiler%sout", root, HOLO_SEP_STR, HOLO_SEP_STR);
    holo_mkdir(def_out);
    snprintf(def_out, sizeof(def_out), "%s%scompiler%sout%soci", root, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR);
    const char *out_dir = (argc >= 3) ? argv[2] : def_out;
    return cmd_bootstrap(&m, root, idx_path, llvm_bin, out_dir);
  }
  if (strcmp(argv[1], "check") == 0) {
    bool verify_cas = (argc >= 3 && strcmp(argv[2], "--verify-cas") == 0);
    return cmd_check(&m, llvm_bin, verify_cas);
  }
  if (strcmp(argv[1], "pack-oci") == 0) {
    if (argc < 3) { fprintf(stderr, "holo-compiler pack-oci: missing <out-dir>\n"); return 1; }
    return cmd_pack_oci(&m, idx_path, llvm_bin, argv[2]);
  }
  fprintf(stderr, "holo-compiler: unknown command '%s'\n", argv[1]);
  return 1;
}
