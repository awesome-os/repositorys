/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-cc-component.c - Programmatic B8G Component ABI v2 wrapper for `b8g-cc`.
 *
 * Built via `holo-build` into `compiler/out/b8g-cc-oci` so JS/TS developers
 * get an auto-generated, runtime-agnostic `B8gCc` class (`b8g_cc.mts`) with
 * `compile()`, `buildOci()`, and `buildVolume()` — zero `child_process` glue.
 */
#include "host-util.h"
#include "b8g-abi.h"

enum {
  CC_PATH_CAP = 512,
  CC_NAME_CAP = 128,
  CC_CMD_CAP = 2048
};

static const component_api_t *g_api = NULL;

static void resolve_oci_bin(char *out, size_t cap) {
  char root[CC_PATH_CAP];
  host_discover_root(root, sizeof(root));
  snprintf(out, cap, "%s%scompiler%sout%soci%sbin",
           root, HOST_SEP_STR, HOST_SEP_STR, HOST_SEP_STR, HOST_SEP_STR);
}

static void fn_compile(component_args_t *args) {
  if (!g_api) return;
  char src[CC_PATH_CAP], out[CC_PATH_CAP], target[CC_NAME_CAP], bin[CC_PATH_CAP], cmd[CC_CMD_CAP];
  snprintf(src, sizeof(src), "%s", g_api->arg_string(args, 0, NULL));
  snprintf(out, sizeof(out), "%s", g_api->arg_string(args, 1, NULL));
  snprintf(target, sizeof(target), "%s", g_api->arg_string(args, 2, NULL));
  resolve_oci_bin(bin, sizeof(bin));

  if (target[0] != '\0') {
    snprintf(cmd, sizeof(cmd),
             "%s\"%s%sb8g-cc%s\" --target=%s -O2 -Wall -Wextra -Wpedantic -Werror -c \"%s\" -o \"%s\"%s",
             host_cmd_open(), bin, HOST_SEP_STR, host_exe_ext(), target, src, out, host_cmd_close());
  } else {
    snprintf(cmd, sizeof(cmd),
             "%s\"%s%sb8g-cc%s\" --b8g-component -O2 -Wall -Wextra -Wpedantic -Werror \"%s\" -o \"%s\"%s",
             host_cmd_open(), bin, HOST_SEP_STR, host_exe_ext(), src, out, host_cmd_close());
  }
  g_api->return_i32(args, system(cmd));
}

static void fn_build_oci(component_args_t *args) {
  if (!g_api) return;
  char src[CC_PATH_CAP], mod[CC_NAME_CAP], out_dir[CC_PATH_CAP], bin[CC_PATH_CAP], cmd[CC_CMD_CAP];
  snprintf(src, sizeof(src), "%s", g_api->arg_string(args, 0, NULL));
  snprintf(mod, sizeof(mod), "%s", g_api->arg_string(args, 1, NULL));
  snprintf(out_dir, sizeof(out_dir), "%s", g_api->arg_string(args, 2, NULL));
  resolve_oci_bin(bin, sizeof(bin));

  snprintf(cmd, sizeof(cmd),
           "%s\"%s%sholo-build%s\" \"%s\" --module=%s --out=\"%s\"%s",
           host_cmd_open(), bin, HOST_SEP_STR, host_exe_ext(), src, mod, out_dir, host_cmd_close());
  g_api->return_i32(args, system(cmd));
}

static void fn_build_volume(component_args_t *args) {
  if (!g_api) return;
  char file[CC_PATH_CAP], out_dir[CC_PATH_CAP], bin[CC_PATH_CAP], cmd[CC_CMD_CAP];
  snprintf(file, sizeof(file), "%s", g_api->arg_string(args, 0, NULL));
  snprintf(out_dir, sizeof(out_dir), "%s", g_api->arg_string(args, 1, NULL));
  resolve_oci_bin(bin, sizeof(bin));

  snprintf(cmd, sizeof(cmd),
           "%s\"%s%sholo-build%s\" --volume \"%s\" --out=\"%s\"%s",
           host_cmd_open(), bin, HOST_SEP_STR, host_exe_ext(), file, out_dir, host_cmd_close());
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
