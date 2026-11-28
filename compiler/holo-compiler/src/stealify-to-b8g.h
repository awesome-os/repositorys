/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/stealify-to-b8g.h - Direct StealifyLang (.mts) -> `b8g-b8g` Mem-Container.
 *
 * ZERO C intermediate, ZERO LLVM, ZERO OS DLL format:
 * lowers StealifyLang functions directly into 32-bit `b8g-b8g` ISA instructions
 * (`kernel/b8g-isa.h`), including 1-cycle hardware `B8G_OP_GATE`.
 *
 * Binary layout (`.b8g` Mem-Container):
 *   u32 magic = 0x49473842 ('B8GI')
 *   u32 fn_count
 *   b8g_bin_export_t exports[fn_count]  (name[32], pc, insn_len)
 *   u32 total_insns
 *   u32 insns[total_insns]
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
#define B8G_BIN_MAX_EXPORTS 32u
#define B8G_BIN_MAX_INSNS 256u

typedef struct {
  char name[32];
  uint32_t pc;
  uint32_t insn_len;
} b8g_bin_export_t;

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

  b8g_bin_export_t exports[B8G_BIN_MAX_EXPORTS];
  uint32_t fn_count = 0;
  uint32_t code[B8G_BIN_MAX_INSNS];
  uint32_t count = 0;

  const char *p = src;
  while (*p && count + 4u < B8G_BIN_MAX_INSNS && fn_count < B8G_BIN_MAX_EXPORTS) {
    sl_skip_ws(&p);
    if (!*p) break;
    if (strncmp(p, "export", 6) == 0 && isspace((unsigned char)p[6])) {
      p += 6;
      sl_skip_ws(&p);
      if (strncmp(p, "function", 8) == 0 && isspace((unsigned char)p[8])) {
        p += 8;
        char fname[64];
        if (!sl_read_ident(&p, fname, sizeof(fname))) break;
        char param1[64] = {0}, param2[64] = {0};
        sl_skip_ws(&p);
        if (*p == '(') {
          p++;
          sl_read_ident(&p, param1, sizeof(param1));
          while (*p && *p != ',' && *p != ')') p++;
          if (*p == ',') {
            p++;
            sl_read_ident(&p, param2, sizeof(param2));
          }
        }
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

          uint32_t start_pc = count;
          if (strstr(body, "^ ") != NULL && strstr(body, "=== 0") != NULL) {
            code[count++] = b8g_insn(B8G_OP_GATE, 0u, 1u, 2u, 0u);
          } else if (strstr(body, " & ") != NULL) {
            code[count++] = b8g_insn(B8G_OP_AND, 0u, 1u, 2u, 0u);
          } else if (strstr(body, " | ") != NULL) {
            code[count++] = b8g_insn(B8G_OP_OR, 0u, 1u, 2u, 0u);
          } else if (strstr(body, " + ") != NULL) {
            code[count++] = b8g_insn(B8G_OP_ADD, 0u, 1u, 2u, 0u);
          } else if (strstr(body, " - ") != NULL) {
            /* Respect non-commutative operand order (e.g. `tail - head` -> r2 - r1) */
            const char *minus = strstr(body, " - ");
            const char *p2_pos = param2[0] ? strstr(body, param2) : NULL;
            bool swapped = (p2_pos != NULL && p2_pos < minus);
            code[count++] = b8g_insn(B8G_OP_SUB, 0u, swapped ? 2u : 1u, swapped ? 1u : 2u, 0u);
          } else if (strstr(body, " * ") != NULL) {
            code[count++] = b8g_insn(B8G_OP_MUL, 0u, 1u, 2u, 0u);
          } else {
            continue;
          }
          code[count++] = b8g_insn(B8G_OP_HALT, 0u, 0u, 0u, 0u);

          memset(&exports[fn_count], 0, sizeof(exports[fn_count]));
          snprintf(exports[fn_count].name, sizeof(exports[fn_count].name), "%s", fname);
          exports[fn_count].pc = start_pc;
          exports[fn_count].insn_len = count - start_pc;
          fn_count++;
          continue;
        }
      }
    }
    p++;
  }
  free(src);

  FILE *fp = fopen(out_b8g_path, "wb");
  if (!fp) {
    fprintf(stderr, "stealify-cc (b8g-b8g): failed to write %s\n", out_b8g_path);
    return false;
  }
  uint32_t hdr[2] = { B8G_BIN_MAGIC, fn_count };
  bool ok = (fwrite(hdr, sizeof(uint32_t), 2u, fp) == 2u) &&
            (fn_count == 0u || fwrite(exports, sizeof(b8g_bin_export_t), fn_count, fp) == fn_count) &&
            (fwrite(&count, sizeof(uint32_t), 1u, fp) == 1u) &&
            (count == 0u || fwrite(code, sizeof(uint32_t), count, fp) == count);
  fclose(fp);
  if (ok) {
    printf("[stealify-cc] emitted native b8g-b8g Mem-Container (0 C, 0 LLVM): %s (%u fns, %u insns)\n",
           out_b8g_path, (unsigned)fn_count, (unsigned)count);
  }
  return ok;
}

#endif /* HOLO_COMPILER_SRC_STEALIFY_TO_B8G_H */
