/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/inspect-component.h - Zero-drift OCI component introspector (`inspect`).
 *
 * Works on either:
 *   1. An OCI 1.1 image directory (`holo-inspect <oci-dir>`) — reads its
 *      `application/vnd.b8g.interface.v1+json` config blob without executing
 *      a single byte of the binary.
 *   2. A raw compiled `COMPONENT_MODULE` library (`holo-inspect <lib> <mod> [--ts]`) —
 *      runs `init_fn` against a dry-run recording `component_api_t` table.
 */
#ifndef HOLO_COMPILER_SRC_INSPECT_COMPONENT_H
#define HOLO_COMPILER_SRC_INSPECT_COMPONENT_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "b8g-abi.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
typedef HMODULE holo_dl_t;
static holo_dl_t inspect_dl_open(const char *path) { return LoadLibraryA(path); }
static void inspect_dl_close(holo_dl_t lib) { if (lib) FreeLibrary(lib); }
static void *inspect_dl_sym(holo_dl_t lib, const char *name) {
  FARPROC p = GetProcAddress(lib, name);
  void *out = NULL;
  memcpy(&out, &p, sizeof(out));
  return out;
}
#else
#include <dlfcn.h>
typedef void *holo_dl_t;
static holo_dl_t inspect_dl_open(const char *path) {
  return dlopen(path, RTLD_NOW | RTLD_LOCAL);
}
static void inspect_dl_close(holo_dl_t lib) { if (lib) dlclose(lib); }
static void *inspect_dl_sym(holo_dl_t lib, const char *name) {
  return dlsym(lib, name);
}
#endif

#define INSPECT_MAX_CONSTS 128u
#define INSPECT_MAX_METHODS 64u
#define INSPECT_MAX_PARAMS 16u

typedef struct {
  char name[64];
  char type_name[16];
  char value_json[256];
  bool is_string;
} inspect_const_t;

typedef struct {
  char name[64];
  bool fast_path;
  bool typed;
  component_type_t return_type;
  uint8_t param_count;
  component_type_t param_types[INSPECT_MAX_PARAMS];
} inspect_method_t;

typedef struct {
  inspect_const_t consts[INSPECT_MAX_CONSTS];
  uint32_t const_count;
  inspect_method_t methods[INSPECT_MAX_METHODS];
  uint32_t method_count;
} inspect_record_t;

static inspect_record_t g_rec;

static const char *b8g_type_to_str(component_type_t t) {
  switch (t) {
    case COMPONENT_TYPE_VOID: return "void";
    case COMPONENT_TYPE_BOOL: return "bool";
    case COMPONENT_TYPE_I8: return "i8";
    case COMPONENT_TYPE_U8: return "u8";
    case COMPONENT_TYPE_I16: return "i16";
    case COMPONENT_TYPE_U16: return "u16";
    case COMPONENT_TYPE_I32: return "i32";
    case COMPONENT_TYPE_U32: return "u32";
    case COMPONENT_TYPE_I64: return "i64";
    case COMPONENT_TYPE_U64: return "u64";
    case COMPONENT_TYPE_F32: return "f32";
    case COMPONENT_TYPE_F64: return "f64";
    case COMPONENT_TYPE_POINTER: return "pointer";
    case COMPONENT_TYPE_BUFFER: return "buffer";
    case COMPONENT_TYPE_STRING: return "string";
    case COMPONENT_TYPE_U32ARRAY: return "u32array";
    case COMPONENT_TYPE_CAPABILITY: return "capability";
    case COMPONENT_TYPE_PROMISE_CAP: return "promise_cap";
  }
  return "unknown";
}

static const char *b8g_type_to_ts(component_type_t t) {
  switch (t) {
    case COMPONENT_TYPE_VOID: return "void";
    case COMPONENT_TYPE_BOOL: return "boolean";
    case COMPONENT_TYPE_STRING: return "string";
    case COMPONENT_TYPE_BUFFER: return "Uint8Array";
    case COMPONENT_TYPE_U32ARRAY: return "Uint32Array";
    case COMPONENT_TYPE_I8:
    case COMPONENT_TYPE_U8:
    case COMPONENT_TYPE_I16:
    case COMPONENT_TYPE_U16:
    case COMPONENT_TYPE_I32:
    case COMPONENT_TYPE_U32:
    case COMPONENT_TYPE_I64:
    case COMPONENT_TYPE_U64:
    case COMPONENT_TYPE_F32:
    case COMPONENT_TYPE_F64: return "number";
    default: return "unknown";
  }
}

static void rec_add_const(const char *name, const char *type_name,
                          const char *val_json, bool is_str) {
  if (!name || g_rec.const_count >= INSPECT_MAX_CONSTS) return;
  inspect_const_t *c = &g_rec.consts[g_rec.const_count++];
  snprintf(c->name, sizeof(c->name), "%s", name);
  snprintf(c->type_name, sizeof(c->type_name), "%s", type_name);
  snprintf(c->value_json, sizeof(c->value_json), "%s", val_json);
  c->is_string = is_str;
}

static void rec_set_i32(component_module_t *m, const char *n, int32_t v) {
  (void)m; char buf[32]; snprintf(buf, sizeof(buf), "%d", v);
  rec_add_const(n, "i32", buf, false);
}
static void rec_set_u32(component_module_t *m, const char *n, uint32_t v) {
  (void)m; char buf[32]; snprintf(buf, sizeof(buf), "%u", v);
  rec_add_const(n, "u32", buf, false);
}
static void rec_set_i64(component_module_t *m, const char *n, int64_t v) {
  (void)m; char buf[32]; snprintf(buf, sizeof(buf), "%lld", (long long)v);
  rec_add_const(n, "i64", buf, false);
}
static void rec_set_u64(component_module_t *m, const char *n, uint64_t v) {
  (void)m; char buf[32]; snprintf(buf, sizeof(buf), "%llu", (unsigned long long)v);
  rec_add_const(n, "u64", buf, false);
}
static void rec_set_f64(component_module_t *m, const char *n, double v) {
  (void)m; char buf[64]; snprintf(buf, sizeof(buf), "%.17g", v);
  rec_add_const(n, "f64", buf, false);
}
static void rec_set_str(component_module_t *m, const char *n, const char *v) {
  (void)m; char buf[256]; snprintf(buf, sizeof(buf), "\"%s\"", v ? v : "");
  rec_add_const(n, "string", buf, true);
}

static void rec_set_method(component_module_t *m, const char *name,
                           component_callback_fn fn) {
  (void)m; (void)fn;
  if (!name || g_rec.method_count >= INSPECT_MAX_METHODS) return;
  inspect_method_t *mt = &g_rec.methods[g_rec.method_count++];
  memset(mt, 0, sizeof(*mt));
  snprintf(mt->name, sizeof(mt->name), "%s", name);
}

static void rec_set_fast_method(component_module_t *m,
                                const component_fast_call_def_t *def) {
  (void)m;
  if (!def || !def->name || g_rec.method_count >= INSPECT_MAX_METHODS) return;
  inspect_method_t *mt = &g_rec.methods[g_rec.method_count++];
  memset(mt, 0, sizeof(*mt));
  snprintf(mt->name, sizeof(mt->name), "%s", def->name);
  mt->fast_path = (def->fast_fn != NULL);
  mt->typed = true;
  mt->return_type = def->return_type;
  mt->param_count = def->param_count < INSPECT_MAX_PARAMS
                        ? def->param_count
                        : (uint8_t)INSPECT_MAX_PARAMS;
  for (uint8_t i = 0; i < mt->param_count; ++i) {
    mt->param_types[i] = def->param_types ? def->param_types[i] : COMPONENT_TYPE_VOID;
  }
}

static const component_api_t g_inspect_api = {
    COMPONENT_API_VERSION,
    NULL, NULL,
    rec_set_method, rec_set_fast_method,
    NULL, NULL,
    rec_set_i32, rec_set_u32, rec_set_i64, rec_set_u64, rec_set_f64, rec_set_str,
    NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
    NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL
};

typedef void *(*inspect_reg_fn)(void);

static bool inspect_record_library(const char *lib_path, const char *mod_name,
                                   uint32_t *out_abi_ver) {
  memset(&g_rec, 0, sizeof(g_rec));
  holo_dl_t lib = inspect_dl_open(lib_path);
  if (!lib) {
    fprintf(stderr, "holo-inspect: failed to open %s\n", lib_path);
    return false;
  }

  char sym_name[256];
  snprintf(sym_name, sizeof(sym_name), "_register_%s", mod_name);
  void *sym_raw = inspect_dl_sym(lib, sym_name);
  if (!sym_raw) {
    inspect_dl_close(lib);
    fprintf(stderr, "holo-inspect: symbol %s not found\n", sym_name);
    return false;
  }

  inspect_reg_fn reg_fn = NULL;
  memcpy(&reg_fn, &sym_raw, sizeof(reg_fn));
  const component_module_descriptor_t *desc =
      (const component_module_descriptor_t *)reg_fn();
  if (!b8g_module_descriptor_is_valid(desc, COMPONENT_API_VERSION)) {
    inspect_dl_close(lib);
    fprintf(stderr, "holo-inspect: invalid 'LOAB' descriptor\n");
    return false;
  }

  if (desc->init_fn(NULL, NULL, &g_inspect_api) != 0) {
    inspect_dl_close(lib);
    fprintf(stderr, "holo-inspect: init_fn returned non-zero\n");
    return false;
  }

  if (out_abi_ver) *out_abi_ver = desc->version;
  inspect_dl_close(lib);
  return true;
}

static size_t inspect_format_interface_json(const char *mod_name,
                                            uint32_t abi_ver,
                                            const char *digest_hex,
                                            char *out, size_t cap) {
  size_t pos = 0;
  pos += (size_t)snprintf(
      out + pos, cap - pos,
      "{\n"
      "  \"mediaType\": \"application/vnd.b8g.interface.v1+json\",\n"
      "  \"module\": \"%s\",\n"
      "  \"symbol\": \"_register_%s\",\n"
      "  \"abiVersion\": %u,\n"
      "  \"digest\": \"sha512:%s\",\n"
      "  \"constants\": [\n",
      mod_name, mod_name, (unsigned)abi_ver, digest_hex);

  for (uint32_t i = 0; i < g_rec.const_count && pos < cap; ++i) {
    const inspect_const_t *c = &g_rec.consts[i];
    pos += (size_t)snprintf(
        out + pos, cap - pos,
        "    { \"name\": \"%s\", \"type\": \"%s\", \"value\": %s }%s\n",
        c->name, c->type_name, c->value_json,
        (i + 1u < g_rec.const_count) ? "," : "");
  }
  pos += (size_t)snprintf(out + pos, cap - pos, "  ],\n  \"methods\": [\n");
  for (uint32_t i = 0; i < g_rec.method_count && pos < cap; ++i) {
    const inspect_method_t *m = &g_rec.methods[i];
    pos += (size_t)snprintf(out + pos, cap - pos,
                            "    { \"name\": \"%s\", \"fastPath\": %s",
                            m->name, m->fast_path ? "true" : "false");
    if (m->typed) {
      pos += (size_t)snprintf(out + pos, cap - pos, ", \"params\": [");
      for (uint8_t p = 0; p < m->param_count && pos < cap; ++p) {
        pos += (size_t)snprintf(out + pos, cap - pos, "%s\"%s\"",
                                p > 0 ? ", " : "", b8g_type_to_str(m->param_types[p]));
      }
      pos += (size_t)snprintf(out + pos, cap - pos, "], \"returns\": \"%s\"",
                              b8g_type_to_str(m->return_type));
    } else {
      pos += (size_t)snprintf(out + pos, cap - pos,
                              ", \"params\": \"dynamic\", \"returns\": \"dynamic\"");
    }
    pos += (size_t)snprintf(out + pos, cap - pos, " }%s\n",
                            (i + 1u < g_rec.method_count) ? "," : "");
  }
  pos += (size_t)snprintf(out + pos, cap - pos, "  ]\n}\n");
  return pos;
}

static void print_inspect_ts(const char *mod_name) {
  printf("// Auto-generated by `holo-inspect --ts` (zero-drift)\n");
  printf("export interface %sComponent extends Record<string, unknown> {\n", mod_name);
  for (uint32_t i = 0; i < g_rec.const_count; ++i) {
    const inspect_const_t *c = &g_rec.consts[i];
    printf("  readonly %s: %s; // %s = %s\n", c->name,
           c->is_string ? "string" : "number", c->type_name, c->value_json);
  }
  for (uint32_t i = 0; i < g_rec.method_count; ++i) {
    const inspect_method_t *m = &g_rec.methods[i];
    if (!m->typed) {
      printf("  %s(...args: unknown[]): unknown;\n", m->name);
      continue;
    }
    printf("  %s(", m->name);
    for (uint8_t p = 0; p < m->param_count; ++p) {
      printf("%sarg%u: %s", p > 0 ? ", " : "", (unsigned)p,
             b8g_type_to_ts(m->param_types[p]));
    }
    printf("): %s;\n", b8g_type_to_ts(m->return_type));
  }
  printf("}\n");
}

static void snake_to_pascal(const char *in, char *out, size_t cap) {
  size_t pos = 0;
  bool cap_next = true;
  for (const char *p = in; *p && pos + 1u < cap; ++p) {
    if (*p == '_' || *p == '-') {
      cap_next = true;
    } else {
      char c = *p;
      if (cap_next && c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
      out[pos++] = c;
      cap_next = false;
    }
  }
  out[pos] = '\0';
}

static void fprint_inspect_mts(FILE *fp, const char *mod_name, const char *digest_hex) {
  char cls_name[128];
  snake_to_pascal(mod_name, cls_name, sizeof(cls_name));

  fprintf(fp, "/* Auto-generated by `holo-inspect --mts` (runtime-agnostic, zero Node deps) */\n");
  fprintf(fp, "export interface %sApi extends Record<string, unknown> {\n", cls_name);
  for (uint32_t i = 0; i < g_rec.const_count; ++i) {
    const inspect_const_t *c = &g_rec.consts[i];
    fprintf(fp, "  readonly %s: %s; // %s = %s\n", c->name,
            c->is_string ? "string" : "number", c->type_name, c->value_json);
  }
  for (uint32_t i = 0; i < g_rec.method_count; ++i) {
    const inspect_method_t *m = &g_rec.methods[i];
    if (!m->typed) {
      fprintf(fp, "  %s(...args: unknown[]): unknown;\n", m->name);
      continue;
    }
    fprintf(fp, "  %s(", m->name);
    for (uint8_t p = 0; p < m->param_count; ++p) {
      fprintf(fp, "%sarg%u: %s", p > 0 ? ", " : "", (unsigned)p,
              b8g_type_to_ts(m->param_types[p]));
    }
    fprintf(fp, "): %s;\n", b8g_type_to_ts(m->return_type));
  }
  fprintf(fp, "}\n\n");
  fprintf(fp, "type B8gLoader = <T>(name: string, digest: string) => T;\n");
  fprintf(fp, "function _bind(): %sApi {\n", cls_name);
  fprintf(fp, "  const load = (globalThis as { __b8g_load?: B8gLoader }).__b8g_load;\n");
  fprintf(fp, "  if (!load) {\n");
  fprintf(fp, "    throw new Error('Missing B8G host loader (__b8g_load). Register a host runtime before using %s.');\n", cls_name);
  fprintf(fp, "  }\n");
  fprintf(fp, "  return load<%sApi>('%s', 'sha512:%s');\n", cls_name, mod_name, digest_hex);
  fprintf(fp, "}\n\n");

  fprintf(fp, "const _m = _bind();\n\n");

  /* Idiomatic JS/TS class abstracting all native B8G details */
  fprintf(fp, "export class %s {\n", cls_name);
  fprintf(fp, "  static readonly module = '%s';\n", mod_name);
  fprintf(fp, "  static readonly digest = 'sha512:%s';\n", digest_hex);
  fprintf(fp, "  static readonly abiVersion = %u;\n", (unsigned)COMPONENT_API_VERSION);
  fprintf(fp, "  private readonly _raw: %sApi;\n\n", cls_name);
  for (uint32_t i = 0; i < g_rec.const_count; ++i) {
    const inspect_const_t *c = &g_rec.consts[i];
    fprintf(fp, "  readonly %s: %s;\n", c->name, c->is_string ? "string" : "number");
  }
  fprintf(fp, "\n  constructor(raw: %sApi = _m) {\n", cls_name);
  fprintf(fp, "    this._raw = raw;\n");
  for (uint32_t i = 0; i < g_rec.const_count; ++i) {
    const inspect_const_t *c = &g_rec.consts[i];
    fprintf(fp, "    this.%s = raw.%s;\n", c->name, c->name);
  }
  fprintf(fp, "  }\n\n");
  for (uint32_t i = 0; i < g_rec.method_count; ++i) {
    const inspect_method_t *m = &g_rec.methods[i];
    if (!m->typed) {
      fprintf(fp, "  %s(...args: unknown[]): unknown { return this._raw.%s(...args); }\n",
              m->name, m->name);
      continue;
    }
    fprintf(fp, "  %s(", m->name);
    for (uint8_t p = 0; p < m->param_count; ++p) {
      fprintf(fp, "%sarg%u: %s", p > 0 ? ", " : "", (unsigned)p,
              b8g_type_to_ts(m->param_types[p]));
    }
    fprintf(fp, "): %s {\n    return this._raw.%s(", b8g_type_to_ts(m->return_type), m->name);
    for (uint8_t p = 0; p < m->param_count; ++p) {
      fprintf(fp, "%sarg%u", p > 0 ? ", " : "", (unsigned)p);
    }
    fprintf(fp, ");\n  }\n");
  }
  fprintf(fp, "\n  [Symbol.dispose](): void {}\n");
  fprintf(fp, "}\n\n");

  /* Direct top-level named exports for functional-style imports */
  for (uint32_t i = 0; i < g_rec.const_count; ++i) {
    const inspect_const_t *c = &g_rec.consts[i];
    fprintf(fp, "export const %s: %s = _m.%s;\n", c->name,
            c->is_string ? "string" : "number", c->name);
  }
  for (uint32_t i = 0; i < g_rec.method_count; ++i) {
    const inspect_method_t *m = &g_rec.methods[i];
    if (!m->typed) {
      fprintf(fp, "export const %s: (...args: unknown[]) => unknown = _m.%s;\n", m->name, m->name);
      continue;
    }
    fprintf(fp, "export const %s: (", m->name);
    for (uint8_t p = 0; p < m->param_count; ++p) {
      fprintf(fp, "%sarg%u: %s", p > 0 ? ", " : "", (unsigned)p,
              b8g_type_to_ts(m->param_types[p]));
    }
    fprintf(fp, ") => %s = _m.%s;\n", b8g_type_to_ts(m->return_type), m->name);
  }
}

static void print_inspect_mts(const char *mod_name, const char *digest_hex) {
  fprint_inspect_mts(stdout, mod_name, digest_hex);
}

static char *inspect_read_text_file(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (sz <= 0 || sz > 2 * 1024 * 1024) { fclose(f); return NULL; }
  char *buf = (char *)malloc((size_t)sz + 1u);
  if (!buf) { fclose(f); return NULL; }
  size_t rd = fread(buf, 1u, (size_t)sz, f);
  buf[rd] = '\0';
  fclose(f);
  return buf;
}

typedef enum {
  INSPECT_FMT_JSON = 0,
  INSPECT_FMT_TS = 1,
  INSPECT_FMT_MTS = 2
} inspect_fmt_t;

static int cmd_inspect_oci_dir(const char *oci_dir, inspect_fmt_t fmt) {
  char man_path[640];
  snprintf(man_path, sizeof(man_path), "%s%smanifest.json", oci_dir, HOLO_SEP_STR);
  char *manifest = inspect_read_text_file(man_path);
  if (!manifest) {
    fprintf(stderr, "holo-inspect: missing %s\n", man_path);
    return 1;
  }

  if (fmt == INSPECT_FMT_MTS) {
    char mod_name[128] = {0};
    bool has_mod = extract_json_str(manifest, "app.b8g.interface.module",
                                    mod_name, sizeof(mod_name));
    free(manifest);
    if (!has_mod) {
      fprintf(stderr, "holo-inspect: manifest missing app.b8g.interface.module\n");
      return 1;
    }
    char mts_path[768];
    snprintf(mts_path, sizeof(mts_path), "%s%s%s.mts", oci_dir, HOLO_SEP_STR, mod_name);
    char *mts_txt = inspect_read_text_file(mts_path);
    if (!mts_txt) {
      fprintf(stderr, "holo-inspect: missing generated %s\n", mts_path);
      return 1;
    }
    fputs(mts_txt, stdout);
    free(mts_txt);
    return 0;
  }

  const char *cfg_sec = strstr(manifest, "\"config\"");
  char cfg_dig[160] = {0};
  if (!cfg_sec || !extract_json_str(cfg_sec, "digest", cfg_dig, sizeof(cfg_dig)) ||
      strncmp(cfg_dig, "sha512:", 7) != 0) {
    free(manifest);
    fprintf(stderr, "holo-inspect: manifest missing sha512 config digest\n");
    return 1;
  }
  free(manifest);

  char blob_path[768];
  snprintf(blob_path, sizeof(blob_path), "%s%sblobs%ssha512%s%s",
           oci_dir, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, cfg_dig + 7);
  char *cfg_json = inspect_read_text_file(blob_path);
  if (!cfg_json) {
    fprintf(stderr, "holo-inspect: missing config blob %s\n", blob_path);
    return 1;
  }
  fputs(cfg_json, stdout);
  free(cfg_json);
  return 0;
}

static int cmd_inspect_component(const char *target_path, const char *mod_name,
                                 inspect_fmt_t fmt) {
  char probe[640];
  snprintf(probe, sizeof(probe), "%s%smanifest.json", target_path, HOLO_SEP_STR);
  if (holo_exists(probe)) {
    return cmd_inspect_oci_dir(target_path, fmt);
  }
  if (!mod_name || mod_name[0] == '\0') {
    fprintf(stderr, "holo-inspect: missing <module> name for raw library %s\n",
            target_path);
    return 1;
  }

  uint32_t abi_ver = 0;
  if (!inspect_record_library(target_path, mod_name, &abi_ver)) return 1;
  if (fmt == INSPECT_FMT_TS) {
    print_inspect_ts(mod_name);
    return 0;
  }

  char digest_hex[129] = {0};
  sha512_file(target_path, digest_hex);
  if (fmt == INSPECT_FMT_MTS) {
    print_inspect_mts(mod_name, digest_hex);
    return 0;
  }

  char json[16384];
  inspect_format_interface_json(mod_name, abi_ver, digest_hex, json, sizeof(json));
  fputs(json, stdout);
  return 0;
}

#endif /* HOLO_COMPILER_SRC_INSPECT_COMPONENT_H */
