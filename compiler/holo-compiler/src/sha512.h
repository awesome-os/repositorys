/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/sha512.h - Self-contained FIPS 180-4 SHA-512 (zero external crypto dependencies).
 */
#ifndef HOLO_COMPILER_SRC_SHA512_H
#define HOLO_COMPILER_SRC_SHA512_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static inline void sha512_block(sha512_ctx_t *c, const uint8_t b[128]) {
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

static inline void sha512_init(sha512_ctx_t *c) {
  c->h[0] = 0x6a09e667f3bcc908ULL; c->h[1] = 0xbb67ae8584caa73bULL;
  c->h[2] = 0x3c6ef372fe94f82bULL; c->h[3] = 0xa54ff53a5f1d36f1ULL;
  c->h[4] = 0x510e527fade682d1ULL; c->h[5] = 0x9b05688c2b3e6c1fULL;
  c->h[6] = 0x1f83d9abfb41bd6bULL; c->h[7] = 0x5be0cd19137e2179ULL;
  c->lo = 0; c->hi = 0; c->idx = 0;
}

static inline void sha512_update(sha512_ctx_t *c, const uint8_t *data, size_t len) {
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

static inline void sha512_final_hex(sha512_ctx_t *c, char out_hex[129]) {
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

static inline bool sha512_file(const char *path, char out_hex[129]) {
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

#endif /* HOLO_COMPILER_SRC_SHA512_H */
