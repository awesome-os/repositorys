/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-cc-component.c - Programmatic B8G Component ABI v2 wrapper for `b8g-cc`.
 *
 * Built via `holo-build` into `compiler/out/b8g-cc-oci` so JS/TS developers
 * get an auto-generated, runtime-agnostic `B8gCc` class (`b8g_cc.mts`) with
 * `compile()`, `buildOci()`, and `buildVolume()` — zero `child_process` glue.
 */
#if defined(_WIN32) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "b8g-abi.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define CC_CMD_OPEN  "\""
#define CC_CMD_CLOSE "\""
#define CC_SEP       "\\"
#define CC_EXE       ".exe"
#else
#include <unistd.h>
#define CC_CMD_OPEN  ""
#define CC_CMD_CLOSE ""
#define CC_SEP       "/"
#define CC_EXE       ""
#endif

static const component_api_t *g_api = NULL;

static void resolve_oci_bin(char *out, size_t cap) {
  const char *env_root = getenv("HOLO_B8G_ROOT");
  if (env_root && env_root[0]) {
    snprintf(out, cap, "%s%scompiler%sout%soci%sbin",
             env_root, CC_SEP, CC_SEP, CC_SEP, CC_SEP);
    return;
  }
  snprintf(out, cap, "E:\\awesome-os-repositorys\\compiler\\out\\oci\\bin");
}

static void fn_compile(component_args_t *args) {
  if (!g_api) return;
  char src[512], out[512], target[128], bin[512], cmd[2048];
  snprintf(src, sizeof(src), "%s", g_api->arg_string(args, 0, NULL));
  snprintf(out, sizeof(out), "%s", g_api->arg_string(args, 1, NULL));
  snprintf(target, sizeof(target), "%s", g_api->arg_string(args, 2, NULL));
  resolve_oci_bin(bin, sizeof(bin));

  if (target[0] != '\0') {
    snprintf(cmd, sizeof(cmd),
             CC_CMD_OPEN "\"%s%sb8g-cc%s\" --target=%s -O2 -Wall -Wextra -Wpedantic -Werror -c \"%s\" -o \"%s\"" CC_CMD_CLOSE,
             bin, CC_SEP, CC_EXE, target, src, out);
  } else {
    snprintf(cmd, sizeof(cmd),
             CC_CMD_OPEN "\"%s%sb8g-cc%s\" --b8g-component -O2 -Wall -Wextra -Wpedantic -Werror \"%s\" -o \"%s\"" CC_CMD_CLOSE,
             bin, CC_SEP, CC_EXE, src, out);
  }
  g_api->return_i32(args, system(cmd));
}

static void fn_build_oci(component_args_t *args) {
  if (!g_api) return;
  char src[512], mod[128], out_dir[512], bin[512], cmd[2048];
  snprintf(src, sizeof(src), "%s", g_api->arg_string(args, 0, NULL));
  snprintf(mod, sizeof(mod), "%s", g_api->arg_string(args, 1, NULL));
  snprintf(out_dir, sizeof(out_dir), "%s", g_api->arg_string(args, 2, NULL));
  resolve_oci_bin(bin, sizeof(bin));

  snprintf(cmd, sizeof(cmd),
           CC_CMD_OPEN "\"%s%sholo-build%s\" \"%s\" --module=%s --out=\"%s\"" CC_CMD_CLOSE,
           bin, CC_SEP, CC_EXE, src, mod, out_dir);
  g_api->return_i32(args, system(cmd));
}

static void fn_build_volume(component_args_t *args) {
  if (!g_api) return;
  char file[512], out_dir[512], bin[512], cmd[2048];
  snprintf(file, sizeof(file), "%s", g_api->arg_string(args, 0, NULL));
  snprintf(out_dir, sizeof(out_dir), "%s", g_api->arg_string(args, 1, NULL));
  resolve_oci_bin(bin, sizeof(bin));

  snprintf(cmd, sizeof(cmd),
           CC_CMD_OPEN "\"%s%sholo-build%s\" --volume \"%s\" --out=\"%s\"" CC_CMD_CLOSE,
           bin, CC_SEP, CC_EXE, file, out_dir);
  g_api->return_i32(args, system(cmd));
}

static const component_type_t kCompileParams[3] = {
    COMPONENT_TYPE_STRING, COMPONENT_TYPE_STRING, COMPONENT_TYPE_STRING};
static const component_type_t kBuildOciParams[3] = {
    COMPONENT_TYPE_STRING, COMPONENT_TYPE_STRING, COMPONENT_TYPE_STRING};
static const component_type_t kBuildVolParams[2] = {
    COMPONENT_TYPE_STRING, COMPONENT_TYPE_STRING};

static const component_fast_call_def_t kCompileDef = {
    "compile", NULL, fn_compile, COMPONENT_TYPE_I32, 3, kCompileParams, false};
static const component_fast_call_def_t kBuildOciDef = {
    "buildOci", NULL, fn_build_oci, COMPONENT_TYPE_I32, 3, kBuildOciParams, false};
static const component_fast_call_def_t kBuildVolDef = {
    "buildVolume", NULL, fn_build_volume, COMPONENT_TYPE_I32, 2, kBuildVolParams, false};

static int b8g_cc_comp_init(component_env_t *env, component_module_t *exports,
                            const component_api_t *api) {
  (void)env;
  if (!b8g_api_is_compatible(api, 1)) return -1;
  g_api = api;
  api->set_constant_string(exports, "llvmVersion", "22.1.8");
  api->set_fast_method(exports, &kCompileDef);
  api->set_fast_method(exports, &kBuildOciDef);
  api->set_fast_method(exports, &kBuildVolDef);
  return 0;
}

COMPONENT_MODULE(b8g_cc, b8g_cc_comp_init)
