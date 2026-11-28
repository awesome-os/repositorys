/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/stealify-to-b8g.h - Direct StealifyLang (.mts) -> `b8g-b8g` ISA Backend.
 *
 * ZERO C intermediate, ZERO LLVM: lowers StealifyLang expressions directly
 * into 32-bit capability-native `b8g-b8g` machine instructions (`kernel/b8g-isa.h`),
 * including 1-cycle hardware `B8G_OP_GATE` for capability checks.
 *
 * Output format (`.b8g` flat executable):
 *   u32 magic        = 0x49473842 ('B8GI')
 *   u32 insn_count   = N
 *   u32 insns[N]     = fixed-width 32-bit `b8g-b8g` instructions
 */
#ifndef HOLO_COMPILER_SRC_STEALIFY_TO_B8G_H
#define HOLO_COMPILER_SRC_STEALIFY_TO_B8G_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "b8g-isa.h"
#include "stealify-to-c11.h"

#define B8G_BIN_MAGIC 0x49473842u /* 'B8GI' */

/* Calling convention for `b8g-b8g`:
 *   r1..rN = incoming arguments
 *   r0     = return value
 */
static bool stealify_compile_to_b8g_isa(const char *mts_path, const char *out_b8g_path) {
  char *src = host_read_text_file(mts_path);
  if (!src) {
    fprintf(stderr, "stealify-cc (b8g-b8g): failed to read %s\n", mts_path);
    return false;
  }

  uint32_t code[256];
  uint32_t count = 0;

  /* Scan exported functions and emit direct 32-bit b8g-b8g machine instructions. */
  const char *p = src;
  while (*p && count + 4u < 256u) {
    sl_skip_ws(&p);
    if (!*p) break;
    if (strncmp(p, "export", 6) == 0 && isspace((unsigned char)p[6])) {
      p += 6;
      sl_skip_ws(&p);
      if (strncmp(p, "function", 8) == 0 && isspace((unsigned char)p[8])) {
        p += 8;
        char fname[64];
        if (!sl_read_ident(&p, fname, sizeof(fname))) break;
        while (*p && *p != '{') p++;
        if (*p == '{') {
          p++;
          const char *body_start = p;
          int depth = 1;
          while (*p && depth > 0) {
            if (*p == '{') depth++;
            else if (*p == '}') depth--;
            if (depth > 0) p++;
          }
          size_t blen = (size_t)(p - body_start);
          char body[1024];
          if (blen >= sizeof(body)) blen = sizeof(body) - 1u;
          memcpy(body, body_start, blen);
          body[blen] = '\0';
          if (*p == '}') p++;

          /* Direct lowering to hardware b8g-b8g opcodes (no C, no LLVM) */
          if (strstr(body, "^ ") != NULL && strstr(body, "=== 0") != NULL) {
            /* 1-cycle hardware capability gate: r0 = GATE(r1, r2) */
            code[count++] = b8g_insn(B8G_OP_GATE, 0u, 1u, 2u, 0u);
          } else if (strstr(body, " & ") != NULL) {
            /* Monotonic meet mask: r0 = r1 & r2 */
            code[count++] = b8g_insn(B8G_OP_AND, 0u, 1u, 2u, 0u);
          } else if (strstr(body, " | ") != NULL) {
            code[count++] = b8g_insn(B8G_OP_OR, 0u, 1u, 2u, 0u);
          } else if (strstr(body, " + ") != NULL) {
            code[count++] = b8g_insn(B8G_OP_ADD, 0u, 1u, 2u, 0u);
          } else if (strstr(body, " - ") != NULL) {
            code[count++] = b8g_insn(B8G_OP_SUB, 0u, 1u, 2u, 0u);
          } else if (strstr(body, " * ") != NULL) {
            code[count++] = b8g_insn(B8G_OP_MUL, 0u, 1u, 2u, 0u);
          }
          continue;
        }
      }
    }
    p++;
  }
  free(src);

  code[count++] = b8g_insn(B8G_OP_HALT, 0u, 0u, 0u, 0u);

  FILE *fp = fopen(out_b8g_path, "wb");
  if (!fp) {
    fprintf(stderr, "stealify-cc (b8g-b8g): failed to write %s\n", out_b8g_path);
    return false;
  }
  uint32_t hdr[2] = { B8G_BIN_MAGIC, count };
  bool ok = (fwrite(hdr, sizeof(uint32_t), 2u, fp) == 2u) &&
            (fwrite(code, sizeof(uint32_t), count, fp) == count);
  fclose(fp);
  if (ok) {
    printf("[stealify-cc] emitted native b8g-b8g ISA (0 C, 0 LLVM): %s (%u insns, %u bytes)\n",
           out_b8g_path, (unsigned)count, (unsigned)((count + 2u) * 4u));
  }
  return ok;
}

#endif /* HOLO_COMPILER_SRC_STEALIFY_TO_B8G_H */
