/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * holo-jit-component.c - Programmatic B8G Component ABI v2 wrapper for the
 * in-memory StealifyLang -> `b8g-b8g` ISA compiler + Tier-1 W^X x86_64 JIT.
 *
 * Exports `COMPONENT_MODULE(holo_jit, holo_jit_init)` with:
 *   - `evalB8g(source: string, fnName: string, a0: f64, a1: f64, a2: f64) -> f64`
 *   - `sha512Hex(text: string) -> string`
 */
#include "b8g-prelude.h"
#include "b8g-abi.h"
#include "src/oci/sha512.h"
#include "src/stealify/stealify-to-b8g.h"
#include "src/stealify/b8g-jit-x64.h"

enum {
  HOLO_JIT_CACHE_CAP = 32,
  HOLO_JIT_SHA512_HEX_LEN = 128,
  HOLO_JIT_SHA512_BUF_LEN = 129,
  HOLO_JIT_FN_NAME_CAP = 64,
  HOLO_JIT_ARENA_BYTES = 4096,
  HOLO_JIT_MAX_CPU_STEPS = 65536
};

typedef struct holo_jit_cache_entry {
  char sha512[HOLO_JIT_SHA512_BUF_LEN];
  b8g_bin_export_t exports[B8G_BIN_MAX_EXPORTS];
  uint32_t export_count;
  uint32_t code[B8G_BIN_MAX_INSNS];
  uint32_t code_len;
  bool used;
} holo_jit_cache_entry_t;

static holo_jit_cache_entry_t g_cache[HOLO_JIT_CACHE_CAP];
static uint32_t g_cache_next = 0;
static const component_api_t *g_api = NULL;

static void holo_jit_sha512_hex(const uint8_t *data, size_t len,
                                char out_hex[HOLO_JIT_SHA512_BUF_LEN]) {
  sha512_ctx_t ctx;
  sha512_init(&ctx);
  sha512_update(&ctx, data, len);
  sha512_final_hex(&ctx, out_hex);
}

static const holo_jit_cache_entry_t *holo_jit_cache_lookup(const char *digest) {
  for (uint32_t i = 0; i < HOLO_JIT_CACHE_CAP; ++i) {
    if (g_cache[i].used && strcmp(g_cache[i].sha512, digest) == 0) {
      return &g_cache[i];
    }
  }
  return NULL;
}

static const holo_jit_cache_entry_t *holo_jit_compile_cached(const char *src,
                                                             size_t src_len) {
  char digest[HOLO_JIT_SHA512_BUF_LEN];
  holo_jit_sha512_hex((const uint8_t *)src, src_len, digest);

  const holo_jit_cache_entry_t *hit = holo_jit_cache_lookup(digest);
  if (hit != NULL) return hit;

  uint32_t slot_idx = g_cache_next;
  g_cache_next = (g_cache_next + 1u) % HOLO_JIT_CACHE_CAP;

  holo_jit_cache_entry_t *slot = &g_cache[slot_idx];
  memset(slot, 0, sizeof(*slot));

  if (!stealify_compile_source_to_b8g(src, slot->exports, &slot->export_count,
                                      slot->code, &slot->code_len)) {
    slot->used = false;
    return NULL;
  }

  memcpy(slot->sha512, digest, HOLO_JIT_SHA512_BUF_LEN);
  slot->used = true;
  return slot;
}

static void fn_eval_b8g(component_args_t *args) {
  if (!g_api) return;

  /* Copy arg 0 before reading arg 1: host_arg_string reuses a single scratch buffer. */
  size_t src_len = 0;
  const char *src_raw = g_api->arg_string(args, 0, &src_len);
  char *src_buf = (char *)malloc(src_len + 1u);
  if (!src_buf) {
    g_api->throw_error(args, "holo_jit.evalB8g: out of memory");
    return;
  }
  if (src_len > 0u) memcpy(src_buf, src_raw, src_len);
  src_buf[src_len] = '\0';

  size_t fn_len = 0;
  const char *fn_raw = g_api->arg_string(args, 1, &fn_len);
  char fn_name[HOLO_JIT_FN_NAME_CAP];
  size_t fn_copy = (fn_len < (HOLO_JIT_FN_NAME_CAP - 1u))
                       ? fn_len
                       : (HOLO_JIT_FN_NAME_CAP - 1u);
  if (fn_copy > 0u) memcpy(fn_name, fn_raw, fn_copy);
  fn_name[fn_copy] = '\0';

  int argc = g_api->args_length(args);
  uint64_t call_args[3] = {0u, 0u, 0u};
  for (int i = 0; i < 3; ++i) {
    if (argc > i + 2) {
      double v = g_api->arg_f64(args, i + 2);
      call_args[i] = (v >= 0.0) ? (uint64_t)v : (uint64_t)(int64_t)v;
    }
  }

  const holo_jit_cache_entry_t *mod = holo_jit_compile_cached(src_buf, src_len);
  free(src_buf);
  if (!mod) {
    g_api->throw_error(args, "holo_jit.evalB8g: stealify compilation failed");
    return;
  }

  const b8g_bin_export_t *found = NULL;
  for (uint32_t i = 0; i < mod->export_count; ++i) {
    if (strcmp(mod->exports[i].name, fn_name) == 0) {
      found = &mod->exports[i];
      break;
    }
  }
  if (!found) {
    g_api->throw_error(args, "holo_jit.evalB8g: exported function not found");
    return;
  }

  uint8_t arena_mem[HOLO_JIT_ARENA_BYTES];
  memset(arena_mem, 0, sizeof(arena_mem));

  b8g_cpu_t cpu;
  b8g_cpu_init(&cpu);
  cpu.c[0].base = arena_mem;
  cpu.c[0].len = sizeof(arena_mem);
  cpu.c[0].mask = 0xFFFFFFFFFFFFFFFFULL;
  cpu.c[0].gen = 1u;
  cpu.c[0].tag = true;
  cpu.r[1] = call_args[0];
  cpu.r[2] = call_args[1];
  cpu.r[3] = call_args[2];

  /* Slice & rebase position-independent instructions for Tier-1 x86_64 JIT. */
  uint32_t base_pc = found->pc;
  uint32_t len = found->insn_len;
  if (len > 0u && base_pc <= mod->code_len && len <= (mod->code_len - base_pc)) {
    uint32_t fn_code[B8G_BIN_MAX_INSNS];
    bool has_call = false;
    for (uint32_t k = 0; k < len; ++k) {
      uint32_t w = mod->code[base_pc + k];
      uint32_t op = (w >> 26) & 0x3Fu;
      if (op == B8G_OP_CALL) has_call = true;
      if (op == B8G_OP_JMP || op == B8G_OP_BEQ ||
          op == B8G_OP_BNE || op == B8G_OP_BLT) {
        uint32_t target = w & 0x3FFFu;
        if (target >= base_pc) target -= base_pc;
        w = (w & ~0x3FFFu) | (target & 0x3FFFu);
      }
      fn_code[k] = w;
    }
    if (!has_call) {
      uint64_t jit_res = 0u;
      if (b8g_jit_x64_run(fn_code, len, cpu.r, &jit_res)) {
        g_api->return_f64(args, (double)jit_res);
        return;
      }
    }
  }

  /* Tier-0 fallback: execute on b8g-cpu interpreter over the full module. */
  cpu.pc = base_pc;
  b8g_cpu_trap_t trap = b8g_cpu_run(&cpu, mod->code, mod->code_len,
                                    HOLO_JIT_MAX_CPU_STEPS);
  if (trap != B8G_TRAP_HALTED) {
    g_api->throw_error(args, "holo_jit.evalB8g: b8g_cpu_run trapped");
    return;
  }
  g_api->return_f64(args, (double)cpu.r[0]);
}

static void fn_sha512_hex(component_args_t *args) {
  if (!g_api) return;
  size_t len = 0;
  const char *text = g_api->arg_string(args, 0, &len);
  char hex[HOLO_JIT_SHA512_BUF_LEN];
  holo_jit_sha512_hex((const uint8_t *)text, len, hex);
  g_api->return_string(args, hex, HOLO_JIT_SHA512_HEX_LEN);
}

static const component_type_t kEvalB8gParams[5] = {
    COMPONENT_TYPE_STRING, COMPONENT_TYPE_STRING,
    COMPONENT_TYPE_F64, COMPONENT_TYPE_F64, COMPONENT_TYPE_F64};
static const component_type_t kSha512HexParams[1] = {
    COMPONENT_TYPE_STRING};

static const component_fast_call_def_t kEvalB8gDef = {
    "evalB8g", NULL, fn_eval_b8g, COMPONENT_TYPE_F64, 5, kEvalB8gParams, false};
static const component_fast_call_def_t kSha512HexDef = {
    "sha512Hex", NULL, fn_sha512_hex, COMPONENT_TYPE_STRING, 1, kSha512HexParams, false};

static int holo_jit_init(component_env_t *env, component_module_t *exports,
                         const component_api_t *api) {
  (void)env;
  (void)stealify_compile_to_b8g_isa;
  if (!b8g_api_is_compatible(api, 1)) return -1;
  g_api = api;
  api->set_fast_method(exports, &kEvalB8gDef);
  api->set_fast_method(exports, &kSha512HexDef);
  return 0;
}

COMPONENT_MODULE(holo_jit, holo_jit_init)
