/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * holo-index-test.c - Tests for the zero-parse binary holo-index.bin registry.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "holo-index.h"

int main(void) {
  uint8_t sha_llvm[64], sha_v8[64], sha_kern[64];
  memset(sha_llvm, 0x63, 64u);
  memset(sha_v8, 0xA8, 64u);
  memset(sha_kern, 0xB8, 64u);

  const char *m_llvm = "ghcr.io/awesome-os/llvm:22.1.8";
  const char *m_v8   = "ghcr.io/awesome-os/chromium-baseline:v8";
  const char *m_kern = "file://.awesome-oci/blobs/sha512/";

  holo_index_item_in_t items[3] = {
      { "libv8",      5u, 1u, 18000000u,  sha_v8,   m_v8,   strlen(m_v8) },
      { "llvm-22",    7u, 1u, 104745472u, sha_llvm, m_llvm, strlen(m_llvm) },
      { "b8g-kernel", 10u, 0u, 12968u,    sha_kern, m_kern, strlen(m_kern) },
  };

  uint8_t img[1024] = {0};
  size_t total = holo_index_build(items, 3u, img, sizeof(img));
  assert(total > sizeof(holo_index_hdr_t));
  assert(holo_index_validate(img, total));

  const char *mirror = NULL;
  size_t mlen = 0u;
  const holo_index_entry_t *e = holo_index_lookup(img, total, "llvm-22", 7u, 1u, &mirror, &mlen);
  assert(e != NULL && e->blob_size == 104745472u && e->sha512[0] == 0x63u);
  assert(mlen == strlen(m_llvm) && memcmp(mirror, m_llvm, mlen) == 0);

  e = holo_index_lookup(img, total, "b8g-kernel", 10u, 0u, &mirror, &mlen);
  assert(e != NULL && e->blob_size == 12968u && e->sha512[0] == 0xB8u);

  assert(holo_index_lookup(img, total, "nonexistent", 11u, 0u, NULL, NULL) == NULL);

  /* Corrupt magic -> fail closed */
  img[0] ^= 0xFFu;
  assert(!holo_index_validate(img, total));
  assert(holo_index_lookup(img, total, "llvm-22", 7u, 1u, NULL, NULL) == NULL);

  puts("holo-index-test: zero-parse binary OCI meta-registry passed.");
  return 0;
}
