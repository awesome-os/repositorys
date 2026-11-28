/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/oci-run.h - Verified Native C11 OCI 1.1 Component Runtime (`holo-run`).
 *
 * Reads top-to-bottom:
 *   1. Read `<oci-dir>/manifest.json` for module name & binary SHA-512 digest.
 *   2. Verify the binary blob's SHA-512 digest on disk (fail closed on mismatch).
 *   3. Check `b8g-policy` admissibility (zero ambient authority).
 *   4. Stage & open the verified component, invoke `<method>(args...)`, print result.
 */
#pragma once

#include "b8g-abi.h"
#include "b8g-isa.h"
#include "../stealify/b8g-jit-x64.h"
#include "b8g-policy.h"
#include "b8g-si.h"
#include "inspect-component.h"
#include "oci-build.h"

static uint32_t oci_b8g_si_handler(void *ctx, b8g_ring_entry_t *entry, void *arena) {
  (void)ctx;
  (void)arena;
  entry->tag[0] = entry->payload_len;
  return B8G_STATUS_OK;
}

/* Execute a single Function-Granular CAS blob (`application/vnd.b8g.fn.v1`). */
static bool exec_b8g_fn_cas_blob(const char *blob_path, int call_argc,
                                 char **call_argv, uint64_t *out_val) {
  FILE *fp = fopen(blob_path, "rb");
  if (!fp) return false;
  uint32_t code[B8G_BIN_MAX_INSNS];
  size_t count = fread(code, sizeof(uint32_t), B8G_BIN_MAX_INSNS, fp);
  fclose(fp);
  if (count == 0u) return false;

  uint8_t arena_mem[4096];
  memset(arena_mem, 0, sizeof(arena_mem));
  b8g_cpu_t cpu;
  b8g_cpu_init(&cpu);
  cpu.c[0].base = arena_mem;
  cpu.c[0].len = sizeof(arena_mem);
  cpu.c[0].mask = B8G_SI_CAP_CAS_READ | B8G_SI_CAP_STREAM_PUSH | B8G_SI_CAP_RELEASE;
  cpu.c[0].gen = 1u;
  cpu.c[0].tag = true;
  for (int i = 0; i < call_argc && i < 15; ++i) {
    cpu.r[i + 1] = (uint64_t)strtoull(call_argv[i], NULL, 0);
  }
  /* Tier-1 W^X x86_64 Template JIT fast path (~95% native speed, 0 LLVM) */
  uint64_t jit_res = 0;
  if (b8g_jit_x64_run(code, (uint32_t)count, cpu.r, &jit_res)) {
    if (out_val) *out_val = jit_res;
    return true;
  }
  /* Tier-0 fallback to b8g-cpu interpreter for capability/ring opcodes */
  b8g_cpu_trap_t trap = b8g_cpu_run(&cpu, code, (uint32_t)count, 4096u);
  if (trap != B8G_TRAP_HALTED) {
    fprintf(stderr, "holo-run (fn-cas): CPU trap %u\n", (unsigned)trap);
    return false;
  }
  if (out_val) *out_val = cpu.r[0];
  return true;
}

/* Resolve a CAS blob across: 1) local <oci-dir>/blobs, 2) HOLO_CAS_STORE / --cas,
 * 3) per-volume <drive>:\.awesome-oci\blobs on Windows (zero-copy flat fallback). */
static bool oci_resolve_blob_path(const char *oci_dir, const char *hex,
                                  char *out, size_t cap) {
  snprintf(out, cap, "%s%sblobs%ssha512%s%s",
           oci_dir, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, hex);
  if (holo_exists(out)) return true;

  const char *store = (g_cas_store_dir && g_cas_store_dir[0] != '\0')
                          ? g_cas_store_dir
                          : getenv("HOLO_CAS_STORE");
  if (store && store[0] != '\0') {
    snprintf(out, cap, "%s%sblobs%ssha512%s%s",
             store, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, hex);
    if (holo_exists(out)) return true;
  }
#if defined(_WIN32)
  if (oci_dir && isalpha((unsigned char)oci_dir[0]) && oci_dir[1] == ':') {
    snprintf(out, cap, "%c:\\.awesome-oci\\blobs\\sha512\\%s", oci_dir[0], hex);
    if (holo_exists(out)) return true;
  }
#endif
  return false;
}

/* O(log N) binary lookup in volume.b8g-vol (B8G Volume) when stamped (mirrors holo-index.mts). */
static bool find_fn_cas_in_bin_index(const char *oci_dir, const char *method_name,
                                     char out_hex[129]) {
  char idx_path[640];
  snprintf(idx_path, sizeof(idx_path), "%s%svolume.b8g-vol", oci_dir, HOLO_SEP_STR);
  FILE *fp = fopen(idx_path, "rb");
  if (!fp) return false;
  holo_bin_idx_hdr_t hdr;
  if (fread(&hdr, sizeof(hdr), 1u, fp) != 1u ||
      hdr.magic != (uint64_t)B8G_VTABLE_MAGIC_V3 || hdr.version != 3u ||
      hdr.count == 0u || hdr.count > B8G_BIN_MAX_EXPORTS) {
    fclose(fp);
    return false;
  }
  holo_bin_idx_entry_t entries[B8G_BIN_MAX_EXPORTS];
  if (fread(entries, sizeof(holo_bin_idx_entry_t), (size_t)hdr.count, fp) != (size_t)hdr.count) {
    fclose(fp);
    return false;
  }
  fclose(fp);
  uint64_t want = holo_fnv1a64(method_name);
  uint32_t lo = 0u, hi = (uint32_t)hdr.count;
  while (lo < hi) {
    uint32_t mid = lo + ((hi - lo) >> 1);
    if (entries[mid].key_hash64 < want) lo = mid + 1u;
    else if (entries[mid].key_hash64 > want) hi = mid;
    else {
      memcpy(out_hex, entries[mid].sha512_hex, 128u);
      out_hex[128] = '\0';
      return true;
    }
  }
  return false;
}

static bool find_fn_cas_digest(const char *manifest, const char *method_name,
                               char out_hex[129]) {
  char pat[128];
  snprintf(pat, sizeof(pat), "\"app.b8g.fn\": \"%s\"", method_name);
  const char *hit = strstr(manifest, pat);
  if (!hit) return false;
  /* Walk backwards to the enclosing layer object's `"digest": "sha512:..."` */
  const char *p = hit;
  while (p > manifest && *p != '{') --p;
  while (p > manifest && strncmp(p, "\"digest\"", 8) != 0) --p;
  char dig[160] = {0};
  if (strncmp(p, "\"digest\"", 8) == 0 &&
      extract_json_str(p, "digest", dig, sizeof(dig)) &&
      strncmp(dig, "sha512:", 7) == 0) {
    snprintf(out_hex, 129u, "%s", dig + 7);
    return true;
  }
  return false;
}

static int run_b8g_isa_mem_container(const char *blob_path, const char *method_name,
                                     int call_argc, char **call_argv) {
  FILE *fp = fopen(blob_path, "rb");
  if (!fp) {
    fprintf(stderr, "holo-run (b8g-b8g): failed to open %s\n", blob_path);
    return 1;
  }
  uint32_t hdr[2] = {0, 0};
  if (fread(hdr, sizeof(uint32_t), 2u, fp) != 2u || hdr[0] != B8G_BIN_MAGIC) {
    fclose(fp);
    fprintf(stderr, "holo-run (b8g-b8g): invalid B8GI magic\n");
    return 1;
  }
  uint32_t fn_count = hdr[1];
  if (fn_count > B8G_BIN_MAX_EXPORTS) {
    fclose(fp);
    return 1;
  }
  b8g_bin_export_t exports[B8G_BIN_MAX_EXPORTS];
  if (fn_count > 0u && fread(exports, sizeof(b8g_bin_export_t), fn_count, fp) != fn_count) {
    fclose(fp);
    return 1;
  }
  uint32_t total_insns = 0;
  uint32_t code[B8G_BIN_MAX_INSNS];
  if (fread(&total_insns, sizeof(uint32_t), 1u, fp) != 1u ||
      total_insns > B8G_BIN_MAX_INSNS ||
      (total_insns > 0u && fread(code, sizeof(uint32_t), total_insns, fp) != total_insns)) {
    fclose(fp);
    return 1;
  }
  fclose(fp);

  const b8g_bin_export_t *found = NULL;
  for (uint32_t i = 0; i < fn_count; ++i) {
    if (strcmp(exports[i].name, method_name) == 0) {
      found = &exports[i];
      break;
    }
  }
  if (!found) {
    fprintf(stderr, "holo-run (b8g-b8g): method '%s' not found in Mem-Container\n", method_name);
    return 1;
  }

  /* Attach a live 4 KB B8G_ARENA_V1 + Mode B ring + b8g-policy guard to b8g-cpu */
  uint8_t arena_mem[4096];
  memset(arena_mem, 0, sizeof(arena_mem));
  b8g_task_arena_t ext_arena;
  memset(&ext_arena, 0, sizeof(ext_arena));
  ext_arena.magic = B8G_ARENA_MAGIC_V3;
  ext_arena.abi_version = B8G_ARENA_VERSION;
  ext_arena.state = B8G_TASK_STATE_LIVE;

  b8g_ring_entry_t sq[4], cq[4];
  memset(sq, 0, sizeof(sq));
  memset(cq, 0, sizeof(cq));
  /* Pre-seed one B8G-SI STREAM_PUSH entry so `b8gKick(1)` drains it live */
  sq[0].opcode = B8G_SI_OP_STREAM_PUSH;
  sq[0].cap_handle = 1u;
  sq[0].payload_len = 16u;
  ext_arena.sq_tail = 1u;

  b8g_policy_guard_t gstate;
  memset(&gstate, 0, sizeof(gstate));
  gstate.effective.cap_mask = B8G_SI_CAP_CAS_READ | B8G_SI_CAP_STREAM_PUSH | B8G_SI_CAP_RELEASE;
  b8g_guard_vtable_t gvt = b8g_policy_make_guard(&gstate);

  b8g_kernel_t k;
  b8g_kernel_init(&k, &gvt);
  static const b8g_cap_spec_t kCaps[1] = {
      { 1u, 0u, oci_b8g_si_handler, NULL, 0x101u, B8G_SI_CAP_STREAM_PUSH }
  };
  static const b8g_task_spec_t kSpec = {
      B8G_TASK_SPEC_HEADER_INIT(0u, 0u), NULL, kCaps, 1u, 1u
  };
  uint32_t task_id = 0u;
  b8g_kernel_materialize(&k, &kSpec, NULL, 0u, &task_id);

  b8g_cpu_t cpu;
  b8g_cpu_init(&cpu);
  cpu.pc = found->pc;
  /* c[0] = hardware-tagged 4 KB task arena capability */
  cpu.c[0].base = arena_mem;
  cpu.c[0].len = sizeof(arena_mem);
  cpu.c[0].mask = gstate.effective.cap_mask;
  cpu.c[0].gen = 1u;
  cpu.c[0].tag = true;
  b8g_cpu_attach_ring(&cpu, &k, task_id, &ext_arena, sq, cq, 4u);

  for (int i = 0; i < call_argc && i < 15; ++i) {
    cpu.r[i + 1] = (uint64_t)strtoull(call_argv[i], NULL, 0);
  }
  b8g_cpu_trap_t trap = b8g_cpu_run(&cpu, code, total_insns, 4096u);
  b8g_kernel_release(&k, task_id);
  if (trap != B8G_TRAP_HALTED) {
    fprintf(stderr, "holo-run (b8g-b8g): CPU trap %u\n", (unsigned)trap);
    return 1;
  }
  printf("%llu\n", (unsigned long long)cpu.r[0]);
  return 0;
}

typedef struct {
  char name[64];
  component_callback_fn fn;
} run_method_t;

static run_method_t g_run_methods[64];
static uint32_t g_run_method_count = 0;

struct component_args {
  int argc;
  char **argv;
  bool threw;
  char result[1024];
  bool has_result;
};

static void run_set_method(component_module_t *m, const char *name,
                           component_callback_fn fn) {
  (void)m;
  if (!name || !fn || g_run_method_count >= 64u) return;
  snprintf(g_run_methods[g_run_method_count].name, 64u, "%s", name);
  g_run_methods[g_run_method_count].fn = fn;
  g_run_method_count++;
}

static void run_set_fast_method(component_module_t *m,
                                const component_fast_call_def_t *def) {
  if (def && def->slow_fn) run_set_method(m, def->name, def->slow_fn);
}

static void run_noop_i32(component_module_t *m, const char *n, int32_t v) { (void)m; (void)n; (void)v; }
static void run_noop_u32(component_module_t *m, const char *n, uint32_t v) { (void)m; (void)n; (void)v; }
static void run_noop_i64(component_module_t *m, const char *n, int64_t v) { (void)m; (void)n; (void)v; }
static void run_noop_u64(component_module_t *m, const char *n, uint64_t v) { (void)m; (void)n; (void)v; }
static void run_noop_f64(component_module_t *m, const char *n, double v) { (void)m; (void)n; (void)v; }
static void run_noop_str(component_module_t *m, const char *n, const char *v) { (void)m; (void)n; (void)v; }

static int run_args_len(component_args_t *a) { return a ? a->argc : 0; }
static bool run_arg_bool(component_args_t *a, int i) {
  return (a && i >= 0 && i < a->argc) &&
         (strcmp(a->argv[i], "true") == 0 || strcmp(a->argv[i], "1") == 0);
}
static int32_t run_arg_i32(component_args_t *a, int i) {
  return (a && i >= 0 && i < a->argc) ? (int32_t)strtol(a->argv[i], NULL, 0) : 0;
}
static uint32_t run_arg_u32(component_args_t *a, int i) {
  return (a && i >= 0 && i < a->argc) ? (uint32_t)strtoul(a->argv[i], NULL, 0) : 0u;
}
static int64_t run_arg_i64(component_args_t *a, int i) {
  return (a && i >= 0 && i < a->argc) ? (int64_t)strtoll(a->argv[i], NULL, 0) : 0;
}
static uint64_t run_arg_u64(component_args_t *a, int i) {
  return (a && i >= 0 && i < a->argc) ? (uint64_t)strtoull(a->argv[i], NULL, 0) : 0u;
}
static double run_arg_f64(component_args_t *a, int i) {
  return (a && i >= 0 && i < a->argc) ? strtod(a->argv[i], NULL) : 0.0;
}
static const char *run_arg_str(component_args_t *a, int i, size_t *len) {
  if (!a || i < 0 || i >= a->argc) { if (len) *len = 0; return ""; }
  if (len) *len = strlen(a->argv[i]);
  return a->argv[i];
}

static void run_ret_void(component_args_t *a) { if (a) a->has_result = false; }
static void run_ret_bool(component_args_t *a, bool v) {
  if (!a) return; snprintf(a->result, sizeof(a->result), "%s", v ? "true" : "false"); a->has_result = true;
}
static void run_ret_i32(component_args_t *a, int32_t v) {
  if (!a) return; snprintf(a->result, sizeof(a->result), "%d", v); a->has_result = true;
}
static void run_ret_u32(component_args_t *a, uint32_t v) {
  if (!a) return; snprintf(a->result, sizeof(a->result), "%u", v); a->has_result = true;
}
static void run_ret_i64(component_args_t *a, int64_t v) {
  if (!a) return; snprintf(a->result, sizeof(a->result), "%lld", (long long)v); a->has_result = true;
}
static void run_ret_u64(component_args_t *a, uint64_t v) {
  if (!a) return; snprintf(a->result, sizeof(a->result), "%llu", (unsigned long long)v); a->has_result = true;
}
static void run_ret_f64(component_args_t *a, double v) {
  if (!a) return; snprintf(a->result, sizeof(a->result), "%.17g", v); a->has_result = true;
}
static void run_ret_str(component_args_t *a, const char *s, size_t len) {
  if (!a || !s) return;
  size_t take = len < sizeof(a->result) - 1u ? len : sizeof(a->result) - 1u;
  memcpy(a->result, s, take);
  a->result[take] = '\0';
  a->has_result = true;
}
static void run_throw(component_args_t *a, const char *msg) {
  if (!a) return;
  fprintf(stderr, "holo-run error: %s\n", msg ? msg : "component error");
  a->threw = true;
}

static const component_api_t g_run_api = {
    COMPONENT_API_VERSION,
    NULL, NULL,
    run_set_method, run_set_fast_method,
    NULL, NULL,
    run_noop_i32, run_noop_u32, run_noop_i64, run_noop_u64, run_noop_f64, run_noop_str,
    run_args_len, run_arg_bool, run_arg_i32, run_arg_u32, run_arg_i64, run_arg_u64,
    run_arg_f64, NULL, run_arg_str, NULL,
    run_ret_void, run_ret_bool, run_ret_i32, run_ret_u32, run_ret_i64, run_ret_u64,
    run_ret_f64, NULL, run_ret_str, NULL,
    NULL, NULL, run_throw,
    NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL
};

static inline uint8_t parse_display_rank(const char *s) {
  if (!s) return B8G_DISPLAY_SECTIUM_ART;
  if (strcmp(s, "headless") == 0) return B8G_DISPLAY_HEADLESS;
  if (strcmp(s, "background") == 0) return B8G_DISPLAY_BACKGROUND;
  if (strcmp(s, "interactive") == 0) return B8G_DISPLAY_INTERACTIVE;
  if (strcmp(s, "sectium-art") == 0) return B8G_DISPLAY_SECTIUM_ART;
  return B8G_DISPLAY_SECTIUM_ART; /* fail closed */
}

static inline uint8_t parse_locality_zone(const char *s) {
  if (!s) return B8G_LOCALITY_PUBLIC_EDGE;
  if (strcmp(s, "local-ram") == 0) return B8G_LOCALITY_LOCAL_RAM;
  if (strcmp(s, "lan") == 0) return B8G_LOCALITY_LAN;
  if (strcmp(s, "region") == 0) return B8G_LOCALITY_REGION;
  if (strcmp(s, "public-edge") == 0) return B8G_LOCALITY_PUBLIC_EDGE;
  return B8G_LOCALITY_PUBLIC_EDGE; /* fail closed */
}

static inline uint8_t parse_persona_plane(const char *s) {
  if (!s) return B8G_PERSONA_KERNEL_AUDIT;
  if (strcmp(s, "consumer") == 0) return B8G_PERSONA_CONSUMER;
  if (strcmp(s, "creator") == 0) return B8G_PERSONA_CREATOR;
  if (strcmp(s, "devops") == 0) return B8G_PERSONA_DEVOPS;
  if (strcmp(s, "kernel-audit") == 0) return B8G_PERSONA_KERNEL_AUDIT;
  return B8G_PERSONA_KERNEL_AUDIT; /* fail closed */
}

static int cmd_oci_run(const char *oci_dir, const char *method_name,
                       int call_argc, char **call_argv) {
  /* 1. Read OCI manifest.json */
  char man_path[640];
  snprintf(man_path, sizeof(man_path), "%s%smanifest.json", oci_dir, HOLO_SEP_STR);
  char *manifest = host_read_text_file(man_path);
  if (!manifest) {
    fprintf(stderr, "holo-run: missing OCI manifest %s\n", man_path);
    return 1;
  }

  char mod_name[128] = {0}, layer_dig[160] = {0}, layer_mt[128] = {0};
  char pol_display[64] = {0}, pol_locality[64] = {0}, pol_persona[64] = {0};
  const char *layers_sec = strstr(manifest, "\"layers\"");
  bool has_policy = extract_json_str(manifest, "app.b8g.policy.persona",
                                     pol_persona, sizeof(pol_persona));
  if (!has_policy) {
    free(manifest);
    fprintf(stderr,
            "holo-run: '%s' has no b8g-policy (passive Volume, not a runnable Container)\n",
            oci_dir);
    return 1;
  }
  extract_json_str(manifest, "app.b8g.policy.display", pol_display, sizeof(pol_display));
  extract_json_str(manifest, "app.b8g.policy.locality", pol_locality, sizeof(pol_locality));

  b8g_policy_t host_pol = {
      B8G_BOUNDARY_HOST_WIN32, B8G_DISPLAY_HEADLESS, B8G_LIFETIME_ONESHOT,
      B8G_TRANSPORT_ARENA, B8G_LOCALITY_LOCAL_RAM, B8G_PERSONA_CONSUMER,
      0u, 0u, 0u, 1u, 0u};
  b8g_policy_t req_pol = host_pol;
  req_pol.display = parse_display_rank(pol_display);
  req_pol.locality = parse_locality_zone(pol_locality);
  req_pol.persona = parse_persona_plane(pol_persona);

  bool ok = extract_json_str(manifest, "app.b8g.interface.module", mod_name, sizeof(mod_name)) &&
            layers_sec != NULL &&
            extract_json_str(layers_sec, "digest", layer_dig, sizeof(layer_dig)) &&
            strncmp(layer_dig, "sha512:", 7) == 0;
  if (layers_sec) extract_json_str(layers_sec, "mediaType", layer_mt, sizeof(layer_mt));
  char fn_cas_hex[129] = {0};
  bool has_fn_cas = find_fn_cas_in_bin_index(oci_dir, method_name, fn_cas_hex) ||
                    find_fn_cas_digest(manifest, method_name, fn_cas_hex);
  if (!ok) {
    free(manifest);
    fprintf(stderr, "holo-run: invalid OCI component manifest\n");
    return 1;
  }

  /* 2. Policy admissibility gate (zero ambient authority, before touching blobs) */
  uint32_t violations = b8g_policy_check_admissibility(&host_pol, &req_pol);
  if (violations != B8G_POLICY_OK) {
    free(manifest);
    fprintf(stderr,
            "holo-run: policy gate denied execution (violations=0x%x)\n",
            (unsigned)violations);
    return 1;
  }

  /* Fast-path Function-Granular CAS with zero-@ lifecycle supervisor:
   * init -> readiness -> <method> -> preStop -> dispose */
  if (has_fn_cas) {
    bool is_direct_hook = oci_is_lifecycle_hook(method_name);
    if (!is_direct_hook) {
      char hook_hex[129] = {0}, hook_blob[768], hook_actual[129] = {0};
      uint64_t hook_val = 0;
      if (find_fn_cas_digest(manifest, "init", hook_hex)) {
        if (!oci_resolve_blob_path(oci_dir, hook_hex, hook_blob, sizeof(hook_blob)) ||
            !sha512_file(hook_blob, hook_actual) || strcmp(hook_actual, hook_hex) != 0 ||
            !exec_b8g_fn_cas_blob(hook_blob, 0, NULL, &hook_val) || hook_val == 0u) {
          free(manifest);
          fprintf(stderr, "holo-run: lifecycle hook 'init' failed (fail-closed)\n");
          return 1;
        }
      }
      if (find_fn_cas_digest(manifest, "readiness", hook_hex)) {
        char caps_buf[32];
        snprintf(caps_buf, sizeof(caps_buf), "%u",
                 (unsigned)(B8G_SI_CAP_CAS_READ | B8G_SI_CAP_STREAM_PUSH | B8G_SI_CAP_RELEASE));
        char *r_argv[1] = { caps_buf };
        if (!oci_resolve_blob_path(oci_dir, hook_hex, hook_blob, sizeof(hook_blob)) ||
            !sha512_file(hook_blob, hook_actual) || strcmp(hook_actual, hook_hex) != 0 ||
            !exec_b8g_fn_cas_blob(hook_blob, 1, r_argv, &hook_val) || hook_val == 0u) {
          free(manifest);
          fprintf(stderr, "holo-run: lifecycle probe 'readiness' denied (fail-closed)\n");
          return 1;
        }
      }
    }

    char fn_blob[768], fn_actual[129] = {0};
    uint64_t fn_res = 0;
    if (!oci_resolve_blob_path(oci_dir, fn_cas_hex, fn_blob, sizeof(fn_blob)) ||
        !sha512_file(fn_blob, fn_actual) || strcmp(fn_actual, fn_cas_hex) != 0 ||
        !exec_b8g_fn_cas_blob(fn_blob, call_argc, call_argv, &fn_res)) {
      free(manifest);
      fprintf(stderr, "holo-run (fn-cas): verification/execution FAILED for %s\n", fn_blob);
      return 1;
    }

    if (!is_direct_hook) {
      const char *teardown[2] = { "preStop", "dispose" };
      for (int h = 0; h < 2; ++h) {
        char hook_hex[129] = {0}, hook_blob[768], hook_actual[129] = {0};
        if (find_fn_cas_digest(manifest, teardown[h], hook_hex)) {
          if (oci_resolve_blob_path(oci_dir, hook_hex, hook_blob, sizeof(hook_blob)) &&
              sha512_file(hook_blob, hook_actual) && strcmp(hook_actual, hook_hex) == 0) {
            (void)exec_b8g_fn_cas_blob(hook_blob, 0, NULL, NULL);
          }
        }
      }
    }
    free(manifest);
    printf("%llu\n", (unsigned long long)fn_res);
    return 0;
  }
  free(manifest);

  /* 3. Verify SHA-512 integrity of the whole binary blob (fail closed!) */
  char blob_path[768], actual_hex[129] = {0};
  if (!oci_resolve_blob_path(oci_dir, layer_dig + 7, blob_path, sizeof(blob_path)) ||
      !sha512_file(blob_path, actual_hex) || strcmp(actual_hex, layer_dig + 7) != 0) {
    fprintf(stderr, "holo-run: SHA-512 verification FAILED for %s (refusing to execute)\n",
            blob_path);
    return 1;
  }

  /* Tier-0 Universal Stub: execute `b8g-b8g` Mem-Container directly on b8g-cpu! */
  if (strcmp(layer_mt, "application/vnd.b8g.isa.v1") == 0) {
    return run_b8g_isa_mem_container(blob_path, method_name, call_argc, call_argv);
  }

  /* 4. Stage verified blob to a runnable shared library path and invoke */
  char staged[640];
#if defined(_WIN32)
  const char *tmp = getenv("TEMP");
  if (!tmp) tmp = ".";
  snprintf(staged, sizeof(staged), "%s\\holo-run-%.16s.dll", tmp, actual_hex);
#else
  snprintf(staged, sizeof(staged), "/tmp/holo-run-%.16s.so", actual_hex);
#endif
  if (!holo_exists(staged) && !oci_copy_file(blob_path, staged)) {
    fprintf(stderr, "holo-run: failed staging verified blob to %s\n", staged);
    return 1;
  }

  holo_dl_t lib = inspect_dl_open(staged);
  if (!lib) {
    fprintf(stderr, "holo-run: failed loading staged component %s\n", staged);
    return 1;
  }

  char sym_name[256];
  snprintf(sym_name, sizeof(sym_name), "_register_%s", mod_name);
  void *sym_raw = inspect_dl_sym(lib, sym_name);
  if (!sym_raw) {
    inspect_dl_close(lib);
    fprintf(stderr, "holo-run: symbol %s not found\n", sym_name);
    return 1;
  }

  inspect_reg_fn reg_fn = NULL;
  memcpy(&reg_fn, &sym_raw, sizeof(reg_fn));
  const component_module_descriptor_t *desc =
      (const component_module_descriptor_t *)reg_fn();
  if (!b8g_module_descriptor_is_valid(desc, COMPONENT_API_VERSION)) {
    inspect_dl_close(lib);
    fprintf(stderr, "holo-run: invalid 'LOAB' descriptor\n");
    return 1;
  }

  g_run_method_count = 0;
  if (desc->init_fn(NULL, NULL, &g_run_api) != 0) {
    inspect_dl_close(lib);
    fprintf(stderr, "holo-run: component init_fn failed\n");
    return 1;
  }

  component_callback_fn target_fn = NULL;
  for (uint32_t i = 0; i < g_run_method_count; ++i) {
    if (strcmp(g_run_methods[i].name, method_name) == 0) {
      target_fn = g_run_methods[i].fn;
      break;
    }
  }
  if (!target_fn) {
    inspect_dl_close(lib);
    fprintf(stderr, "holo-run: method '%s' not exported by '%s'\n", method_name, mod_name);
    return 1;
  }

  struct component_args args;
  memset(&args, 0, sizeof(args));
  args.argc = call_argc;
  args.argv = call_argv;
  target_fn(&args);
  inspect_dl_close(lib);

  if (args.threw) return 1;
  if (args.has_result) puts(args.result);
  return 0;
}

