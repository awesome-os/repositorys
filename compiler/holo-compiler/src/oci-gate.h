/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/oci-gate.h - 3-Gate ABI / Semantic-AST / Compiled-Object SHA-512 Verifier.
 *
 * Computes deterministic OCI annotations for any C11 translation unit:
 *   1. `app.b8g.gate.abi_hash`  — clang `-fdump-record-layouts` SHA-512
 *   2. `app.b8g.gate.ast_hash`  — normalized clang `-ast-dump=json` SHA-512
 *   3. `app.b8g.gate.impl_hash` — compiled `-O2` object file SHA-512
 */
#ifndef HOLO_COMPILER_SRC_OCI_GATE_H
#define HOLO_COMPILER_SRC_OCI_GATE_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "oci-index.h"
#include "sha512.h"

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

#endif /* HOLO_COMPILER_SRC_OCI_GATE_H */
