/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-cc.c - Pure-C11 compiler driver over upstream LLVM clang/clang++ + lld.
 *
 * Features:
 *   - Auto-discovers repo root (walks up from cwd until `kernel/b8g-abi.h` is
 *     found, or uses `HOLO_B8G_ROOT`). Zero env setup required.
 *   - First-class freestanding B8G targets (zero host OS headers/libc):
 *       --target=b8g / x86_64-b8g  -> x86_64-unknown-none-elf  (-ffreestanding -D__B8G__=1)
 *       --target=aarch64-b8g       -> aarch64-unknown-none-elf (-ffreestanding -D__B8G__=1)
 *       --target=riscv64-b8g       -> riscv64-unknown-none-elf (-ffreestanding -mcmodel=medany -D__B8G__=1)
 *       --target=wasm32-b8g        -> wasm32-unknown-unknown   (-ffreestanding -D__B8G__=1)
 *   - Independent host/legacy targets (`--target=x86_64-windows-msvc`, etc.)
 *     pass through unchanged (with `-Ikernel -Isysroot/include`, or pure 1:1
 *     upstream clang via `--legacy`).
 *   - Additional presets: `--b8g-c++`, `--b8g-freestanding`, `--b8g-component`,
 *     `--b8g-wasi`, `--b8g-abi-dump`, `--b8g-ast-dump`, `--b8g-print-config`.
 */
#if defined(_WIN32) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../holo-compiler/src/stealify-to-c11.h"
#include "../holo-compiler/src/stealify-to-b8g.h"

static bool b8g_has_suffix(const char *s, const char *suf) {
  size_t ls = strlen(s), lf = strlen(suf);
  return ls >= lf && strcmp(s + ls - lf, suf) == 0;
}

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <io.h>
#include <process.h>
#define B8G_DEFAULT_BIN "C:\\Program Files\\LLVM-22.1.8\\bin"
#define B8G_SEP '\\'
#define B8G_SEP_STR "\\"
#define b8g_getcwd _getcwd
#define b8g_exists(p) (_access((p), 0) == 0)
#else
#include <unistd.h>
#define B8G_DEFAULT_BIN ""
#define B8G_SEP '/'
#define B8G_SEP_STR "/"
#define b8g_getcwd getcwd
#define b8g_exists(p) (access((p), F_OK) == 0)
#endif

static void resolve_tool(char *buf, size_t cap, const char *root, bool cpp) {
  const char *bin = getenv("HOLO_LLVM_BIN");
  const char *name = cpp ? "clang++" : "clang";
  if (bin != NULL && bin[0] != '\0') {
#if defined(_WIN32)
    snprintf(buf, cap, "%s\\%s.exe", bin, name);
#else
    snprintf(buf, cap, "%s/%s", bin, name);
#endif
    return;
  }
  /* Prefer self-bootstrapped local OCI CAS store (`<root>/compiler/out/oci/bin`). */
  char oci_tool[600];
#if defined(_WIN32)
  snprintf(oci_tool, sizeof(oci_tool), "%s\\compiler\\out\\oci\\bin\\%s.exe", root, name);
#else
  snprintf(oci_tool, sizeof(oci_tool), "%s/compiler/out/oci/bin/%s", root, name);
#endif
  if (b8g_exists(oci_tool)) {
    snprintf(buf, cap, "%s", oci_tool);
    return;
  }
#if defined(_WIN32)
  snprintf(buf, cap, "%s\\%s.exe", B8G_DEFAULT_BIN, name);
#else
  snprintf(buf, cap, "%s", name);
#endif
}

static bool walk_up_for_root(const char *start_dir, char *buf, size_t cap) {
  char cur[512];
  snprintf(cur, sizeof(cur), "%s", start_dir);
  char probe[600];
  for (;;) {
    snprintf(probe, sizeof(probe), "%s%skernel%sb8g-abi.h", cur, B8G_SEP_STR, B8G_SEP_STR);
    if (b8g_exists(probe)) {
      snprintf(buf, cap, "%s", cur);
      return true;
    }
    char *slash = strrchr(cur, B8G_SEP);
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

/* Walks up from cwd (or executable location) until `<dir>/kernel/b8g-abi.h` exists. */
static void discover_root(char *buf, size_t cap) {
  const char *env_root = getenv("HOLO_B8G_ROOT");
  if (env_root != NULL && env_root[0] != '\0') {
    snprintf(buf, cap, "%s", env_root);
    return;
  }
  char cur[512];
  if (b8g_getcwd(cur, (int)sizeof(cur)) != NULL && walk_up_for_root(cur, buf, cap)) {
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

#if defined(_WIN32)
static char *quote_win_arg(const char *arg) {
  bool needs_quote = (arg[0] == '\0');
  for (const char *p = arg; *p != '\0'; ++p) {
    if (*p == ' ' || *p == '\t' || *p == '"') {
      needs_quote = true;
      break;
    }
  }
  size_t len = strlen(arg);
  if (!needs_quote) {
    char *copy = (char *)malloc(len + 1u);
    if (copy != NULL) memcpy(copy, arg, len + 1u);
    return copy;
  }
  char *out = (char *)malloc(len * 2u + 3u);
  if (out == NULL) return NULL;
  size_t j = 0u;
  out[j++] = '"';
  for (size_t i = 0u; i < len; ++i) {
    if (arg[i] == '"') out[j++] = '\\';
    out[j++] = arg[i];
  }
  out[j++] = '"';
  out[j] = '\0';
  return out;
}
#endif

int main(int argc, char **argv) {
  bool legacy = false;
  bool print_cfg = false;
  bool use_cpp = false;
  bool freestanding = false;
  bool component = false;
  bool wasi = false;
  bool abi_dump = false;
  bool ast_dump = false;
  bool is_riscv = false;
  const char *b8g_mapped_target = NULL;
  int b8g_target_arg_idx = -1;
  const char *emit_mts = NULL;
  const char *emit_module = NULL;
  const char *out_file = NULL;
  bool target_b8g_native = false;
  const char *mts_input = NULL;

  for (int i = 1; i < argc; ++i) {
    if (strcmp(argv[i], "--legacy") == 0) legacy = true;
    else if (strcmp(argv[i], "--b8g-print-config") == 0) print_cfg = true;
    else if (strcmp(argv[i], "--b8g-c++") == 0) use_cpp = true;
    else if (strcmp(argv[i], "--b8g-freestanding") == 0) freestanding = true;
    else if (strcmp(argv[i], "--b8g-component") == 0) component = true;
    else if (strcmp(argv[i], "--b8g-wasi") == 0) wasi = true;
    else if (strcmp(argv[i], "--b8g-abi-dump") == 0) abi_dump = true;
    else if (strcmp(argv[i], "--b8g-ast-dump") == 0) ast_dump = true;
    else if (strncmp(argv[i], "--b8g-emit-mts=", 15) == 0) emit_mts = argv[i] + 15;
    else if (strncmp(argv[i], "--b8g-module=", 13) == 0) emit_module = argv[i] + 13;
    else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) out_file = argv[i + 1];
    else if (strcmp(argv[i], "--target=b8g-b8g") == 0) target_b8g_native = true;
    else if (b8g_has_suffix(argv[i], ".mts") || b8g_has_suffix(argv[i], ".ts")) mts_input = argv[i];
    else if (strcmp(argv[i], "--target=b8g") == 0 || strcmp(argv[i], "--target=x86_64-b8g") == 0) {
      b8g_mapped_target = "--target=x86_64-unknown-none-elf";
      b8g_target_arg_idx = i;
      freestanding = true;
    } else if (strcmp(argv[i], "--target=aarch64-b8g") == 0) {
      b8g_mapped_target = "--target=aarch64-unknown-none-elf";
      b8g_target_arg_idx = i;
      freestanding = true;
    } else if (strcmp(argv[i], "--target=riscv64-b8g") == 0) {
      b8g_mapped_target = "--target=riscv64-unknown-none-elf";
      b8g_target_arg_idx = i;
      freestanding = true;
      is_riscv = true;
    } else if (strcmp(argv[i], "--target=wasm32-b8g") == 0) {
      b8g_mapped_target = "--target=wasm32-unknown-unknown";
      b8g_target_arg_idx = i;
      freestanding = true;
    } else if (strncmp(argv[i], "--target=riscv64", 16) == 0) {
      is_riscv = true;
    }
  }

  if (target_b8g_native) {
    if (!mts_input || !out_file) {
      fprintf(stderr, "stealify-cc: --target=b8g-b8g requires <file.mts> and -o <out.b8g>\n");
      return 1;
    }
    return stealify_compile_to_b8g_isa(mts_input, out_file) ? 0 : 1;
  }

  char tool_path[512];
  char root[512];
  discover_root(root, sizeof(root));
  resolve_tool(tool_path, sizeof(tool_path), root, use_cpp);

  char inc_kernel[600];
  char inc_sysroot[600];
  char inc_wasi[600];
  snprintf(inc_kernel, sizeof(inc_kernel), "-I%s%skernel", root, B8G_SEP_STR);
  snprintf(inc_sysroot, sizeof(inc_sysroot), "-I%s%ssysroot%sinclude", root, B8G_SEP_STR, B8G_SEP_STR);
  snprintf(inc_wasi, sizeof(inc_wasi), "-I%s%sinterface%score%swasi", root, B8G_SEP_STR, B8G_SEP_STR, B8G_SEP_STR);

  if (print_cfg) {
    printf("b8g-cc:\n");
    printf("  tool:    %s\n", tool_path);
    printf("  root:    %s\n", root);
    printf("  mode:    %s\n", legacy ? "legacy-1to1" : "b8g-sysroot");
    printf("  kernel:  %s\n", inc_kernel);
    printf("  sysroot: %s\n", inc_sysroot);
    return 0;
  }

  const char **raw_argv = (const char **)malloc((size_t)(argc + 20) * sizeof(const char *));
  if (raw_argv == NULL) return 1;
  int n = 0;
  raw_argv[n++] = tool_path;
  if (!legacy) {
    raw_argv[n++] = inc_kernel;
    raw_argv[n++] = inc_sysroot;
    if (b8g_mapped_target != NULL) {
      raw_argv[n++] = b8g_mapped_target;
      raw_argv[n++] = "-D__B8G__=1";
    }
    if (wasi) {
      raw_argv[n++] = "--target=wasm32-wasip1";
      raw_argv[n++] = inc_wasi;
    }
    if (freestanding) {
      raw_argv[n++] = "-ffreestanding";
      if (is_riscv) raw_argv[n++] = "-mcmodel=medany";
    }
    if (component) {
      raw_argv[n++] = "-shared";
#if !defined(_WIN32)
      raw_argv[n++] = "-fPIC";
      raw_argv[n++] = "-fvisibility=hidden";
#endif
    }
    if (abi_dump) {
      raw_argv[n++] = "-fsyntax-only";
      raw_argv[n++] = "-Xclang";
      raw_argv[n++] = "-fdump-record-layouts";
    }
    if (ast_dump) {
      raw_argv[n++] = "-fsyntax-only";
      raw_argv[n++] = "-Xclang";
      raw_argv[n++] = "-ast-dump=json";
    }
  }
  char lowered_c[600] = {0};
  bool did_lower_mts = false;
  for (int i = 1; i < argc; ++i) {
    if (i == b8g_target_arg_idx ||
        strcmp(argv[i], "--legacy") == 0 ||
        strcmp(argv[i], "--b8g-c++") == 0 ||
        strcmp(argv[i], "--b8g-freestanding") == 0 ||
        strcmp(argv[i], "--b8g-component") == 0 ||
        strcmp(argv[i], "--b8g-wasi") == 0 ||
        strcmp(argv[i], "--b8g-abi-dump") == 0 ||
        strcmp(argv[i], "--b8g-ast-dump") == 0 ||
        strncmp(argv[i], "--b8g-emit-mts=", 15) == 0 ||
        strncmp(argv[i], "--b8g-module=", 13) == 0) {
      continue;
    }
    if (!legacy && !did_lower_mts &&
        (b8g_has_suffix(argv[i], ".mts") || b8g_has_suffix(argv[i], ".ts"))) {
      const char *mod = emit_module ? emit_module : "stealify_mod";
#if defined(_WIN32)
      const char *tmp = getenv("TEMP");
      if (!tmp) tmp = ".";
      snprintf(lowered_c, sizeof(lowered_c), "%s\\b8g-cc-%s.c", tmp, mod);
#else
      snprintf(lowered_c, sizeof(lowered_c), "/tmp/b8g-cc-%s.c", mod);
#endif
      if (!stealify_lower_mts_to_c11(argv[i], mod, lowered_c)) {
        free(raw_argv);
        return 1;
      }
      did_lower_mts = true;
      raw_argv[n++] = "-std=c11";
      raw_argv[n++] = lowered_c;
      continue;
    }
    raw_argv[n++] = argv[i];
  }
  raw_argv[n] = NULL;

#if defined(_WIN32)
  char **win_argv = (char **)malloc((size_t)(n + 1) * sizeof(char *));
  if (win_argv == NULL) { free(raw_argv); return 1; }
  for (int i = 0; i < n; ++i) win_argv[i] = quote_win_arg(raw_argv[i]);
  win_argv[n] = NULL;
  intptr_t rc = _spawnv(_P_WAIT, tool_path, (const char *const *)win_argv);
  for (int i = 0; i < n; ++i) free(win_argv[i]);
  free(win_argv);
  free(raw_argv);
  if (did_lower_mts) remove(lowered_c);
  if (rc < 0) {
    fprintf(stderr, "b8g-cc: failed to launch %s\n", tool_path);
    return 127;
  }
  if (rc == 0 && emit_mts != NULL) {
    if (emit_module == NULL || out_file == NULL) {
      fprintf(stderr, "b8g-cc: --b8g-emit-mts requires --b8g-module=<name> and -o <lib>\n");
      return 1;
    }
    char inspect_path[512];
    snprintf(inspect_path, sizeof(inspect_path), "%s", tool_path);
    char *sep = strrchr(inspect_path, '\\');
    char *fsep = strrchr(inspect_path, '/');
    if (fsep > sep) sep = fsep;
    if (sep) snprintf(sep + 1, sizeof(inspect_path) - (size_t)(sep + 1 - inspect_path), "holo-inspect.exe");
    else snprintf(inspect_path, sizeof(inspect_path), "holo-inspect.exe");
    char icmd[2048];
    snprintf(icmd, sizeof(icmd), "\"\"%s\" \"%s\" \"%s\" --mts > \"%s\"\"",
             inspect_path, out_file, emit_module, emit_mts);
    int irc = system(icmd);
    if (irc != 0) {
      fprintf(stderr, "b8g-cc: failed emitting %s via %s\n", emit_mts, inspect_path);
      return irc;
    }
  }
  return (int)rc;
#else
  execvp(tool_path, (char *const *)raw_argv);
  fprintf(stderr, "b8g-cc: failed to exec %s\n", tool_path);
  free(raw_argv);
  return 127;
#endif
}
