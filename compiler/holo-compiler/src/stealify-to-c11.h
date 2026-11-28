/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/stealify-to-c11.h - Stage-1 StealifyLang (.mts) -> Freestanding C11 Lowering.
 *
 * Lowers typed erasable StealifyLang `.mts` sources (`export const`,
 * `export function` with `i32`/`u32`/`i64`/`u64`/`f64`/`bool` types) straight
 * into pure `-std=c11 -Wall -Wextra -Wpedantic -Werror` `COMPONENT_MODULE` C11
 * code, ready for `b8g-cc` and OCI 1.1 packaging.
 */
#ifndef HOLO_COMPILER_SRC_STEALIFY_TO_C11_H
#define HOLO_COMPILER_SRC_STEALIFY_TO_C11_H

#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *sl_read_text_file(const char *path) {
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

#define SL_MAX_CONSTS 128u
#define SL_MAX_FUNCS 64u
#define SL_MAX_PARAMS 16u

typedef struct {
  char name[64];
  char ts_type[16];
  char value_expr[128];
} sl_const_t;

typedef struct {
  char name[64];
  char ts_type[16];
} sl_param_t;

typedef struct {
  char name[64];
  char ret_type[16];
  sl_param_t params[SL_MAX_PARAMS];
  uint32_t param_count;
  bool exported;
  char body[4096];
} sl_func_t;

static const char *sl_c_type(const char *t) {
  if (strcmp(t, "i32") == 0) return "int32_t";
  if (strcmp(t, "u32") == 0) return "uint32_t";
  if (strcmp(t, "i64") == 0) return "int64_t";
  if (strcmp(t, "u64") == 0) return "uint64_t";
  if (strcmp(t, "f64") == 0 || strcmp(t, "number") == 0) return "double";
  if (strcmp(t, "bool") == 0 || strcmp(t, "boolean") == 0) return "bool";
  return "int64_t";
}

static const char *sl_abi_tag(const char *t) {
  if (strcmp(t, "i32") == 0) return "COMPONENT_TYPE_I32";
  if (strcmp(t, "u32") == 0) return "COMPONENT_TYPE_U32";
  if (strcmp(t, "i64") == 0) return "COMPONENT_TYPE_I64";
  if (strcmp(t, "u64") == 0) return "COMPONENT_TYPE_U64";
  if (strcmp(t, "f64") == 0 || strcmp(t, "number") == 0) return "COMPONENT_TYPE_F64";
  if (strcmp(t, "bool") == 0 || strcmp(t, "boolean") == 0) return "COMPONENT_TYPE_BOOL";
  return "COMPONENT_TYPE_I64";
}

static const char *sl_arg_fn(const char *t) {
  if (strcmp(t, "i32") == 0) return "arg_i32";
  if (strcmp(t, "u32") == 0) return "arg_u32";
  if (strcmp(t, "i64") == 0) return "arg_i64";
  if (strcmp(t, "u64") == 0) return "arg_u64";
  if (strcmp(t, "f64") == 0 || strcmp(t, "number") == 0) return "arg_f64";
  if (strcmp(t, "bool") == 0 || strcmp(t, "boolean") == 0) return "arg_bool";
  return "arg_i64";
}

static const char *sl_ret_fn(const char *t) {
  if (strcmp(t, "i32") == 0) return "return_i32";
  if (strcmp(t, "u32") == 0) return "return_u32";
  if (strcmp(t, "i64") == 0) return "return_i64";
  if (strcmp(t, "u64") == 0) return "return_u64";
  if (strcmp(t, "f64") == 0 || strcmp(t, "number") == 0) return "return_f64";
  if (strcmp(t, "bool") == 0 || strcmp(t, "boolean") == 0) return "return_bool";
  return "return_i64";
}

static const char *sl_const_fn(const char *t) {
  if (strcmp(t, "i32") == 0) return "set_constant_i32";
  if (strcmp(t, "u32") == 0) return "set_constant_u32";
  if (strcmp(t, "i64") == 0) return "set_constant_i64";
  if (strcmp(t, "u64") == 0) return "set_constant_u64";
  if (strcmp(t, "f64") == 0 || strcmp(t, "number") == 0) return "set_constant_f64";
  return "set_constant_i64";
}

static void sl_skip_ws(const char **p) {
  while (**p) {
    if (isspace((unsigned char)**p)) {
      (*p)++;
    } else if ((*p)[0] == '/' && (*p)[1] == '/') {
      while (**p && **p != '\n') (*p)++;
    } else if ((*p)[0] == '/' && (*p)[1] == '*') {
      (*p) += 2;
      while (**p && !((*p)[0] == '*' && (*p)[1] == '/')) (*p)++;
      if (**p) (*p) += 2;
    } else {
      break;
    }
  }
}

static bool sl_read_ident(const char **p, char *out, size_t cap) {
  sl_skip_ws(p);
  size_t n = 0;
  if (!(isalpha((unsigned char)**p) || **p == '_')) return false;
  while (isalnum((unsigned char)**p) || **p == '_') {
    if (n + 1u < cap) out[n++] = **p;
    (*p)++;
  }
  out[n] = '\0';
  return n > 0;
}

static void sl_emit_body_c11(FILE *fp, const char *body) {
  const char *p = body;
  while (*p) {
    /* Rewrite `let name: type =` or `const name: type =` into C11 declarations */
    if ((strncmp(p, "let ", 4) == 0 || strncmp(p, "const ", 6) == 0) &&
        (p == body || isspace((unsigned char)p[-1]) || p[-1] == '{' ||
         p[-1] == ';' || p[-1] == '(')) {
      bool is_const = (p[0] == 'c');
      const char *q = p + (is_const ? 6 : 4);
      char vname[64], vtype[16];
      if (sl_read_ident(&q, vname, sizeof(vname))) {
        sl_skip_ws(&q);
        if (*q == ':') {
          q++;
          if (sl_read_ident(&q, vtype, sizeof(vtype))) {
            fprintf(fp, "%s%s %s", is_const ? "const " : "", sl_c_type(vtype), vname);
            p = q;
            continue;
          }
        }
      }
    }
    /* Strict equality operators -> C11 */
    if (strncmp(p, "===", 3) == 0) { fputs("==", fp); p += 3; continue; }
    if (strncmp(p, "!==", 3) == 0) { fputs("!=", fp); p += 3; continue; }
    fputc(*p++, fp);
  }
}

static bool stealify_lower_mts_to_c11(const char *mts_path, const char *mod_name,
                                      const char *out_c_path) {
  char *src = sl_read_text_file(mts_path);
  if (!src) {
    fprintf(stderr, "stealify-to-c11: failed to read %s\n", mts_path);
    return false;
  }

  sl_const_t consts[SL_MAX_CONSTS];
  sl_func_t funcs[SL_MAX_FUNCS];
  uint32_t const_count = 0, func_count = 0;

  const char *p = src;
  while (*p) {
    sl_skip_ws(&p);
    if (!*p) break;

    if (strncmp(p, "import", 6) == 0 && isspace((unsigned char)p[6])) {
      while (*p && *p != ';') p++;
      if (*p == ';') p++;
      continue;
    }

    if (strncmp(p, "export", 6) == 0 && isspace((unsigned char)p[6])) {
      p += 6;
      sl_skip_ws(&p);
      if (strncmp(p, "const", 5) == 0 && isspace((unsigned char)p[5]) &&
          const_count < SL_MAX_CONSTS) {
        p += 5;
        sl_const_t *c = &consts[const_count];
        memset(c, 0, sizeof(*c));
        if (!sl_read_ident(&p, c->name, sizeof(c->name))) break;
        sl_skip_ws(&p);
        if (*p == ':') { p++; sl_read_ident(&p, c->ts_type, sizeof(c->ts_type)); }
        else snprintf(c->ts_type, sizeof(c->ts_type), "i64");
        sl_skip_ws(&p);
        if (*p == '=') p++;
        sl_skip_ws(&p);
        size_t vn = 0;
        while (*p && *p != ';' && vn + 1u < sizeof(c->value_expr)) {
          c->value_expr[vn++] = *p++;
        }
        c->value_expr[vn] = '\0';
        if (*p == ';') p++;
        const_count++;
        continue;
      }

      if (strncmp(p, "function", 8) == 0 && isspace((unsigned char)p[8]) &&
          func_count < SL_MAX_FUNCS) {
        p += 8;
        sl_func_t *fn = &funcs[func_count];
        memset(fn, 0, sizeof(*fn));
        fn->exported = true;
        if (!sl_read_ident(&p, fn->name, sizeof(fn->name))) break;
        sl_skip_ws(&p);
        if (*p == '(') p++;
        while (*p && *p != ')') {
          sl_skip_ws(&p);
          if (*p == ')') break;
          if (fn->param_count >= SL_MAX_PARAMS) break;
          sl_param_t *pr = &fn->params[fn->param_count];
          if (!sl_read_ident(&p, pr->name, sizeof(pr->name))) break;
          sl_skip_ws(&p);
          if (*p == ':') { p++; sl_read_ident(&p, pr->ts_type, sizeof(pr->ts_type)); }
          else snprintf(pr->ts_type, sizeof(pr->ts_type), "i64");
          fn->param_count++;
          sl_skip_ws(&p);
          if (*p == ',') p++;
        }
        if (*p == ')') p++;
        sl_skip_ws(&p);
        if (*p == ':') { p++; sl_read_ident(&p, fn->ret_type, sizeof(fn->ret_type)); }
        else snprintf(fn->ret_type, sizeof(fn->ret_type), "i64");
        sl_skip_ws(&p);
        if (*p == '{') {
          p++;
          int depth = 1;
          size_t bn = 0;
          while (*p && depth > 0) {
            if (*p == '{') depth++;
            else if (*p == '}') {
              depth--;
              if (depth == 0) { p++; break; }
            }
            if (bn + 1u < sizeof(fn->body)) fn->body[bn++] = *p;
            p++;
          }
          fn->body[bn] = '\0';
        }
        func_count++;
        continue;
      }
    }

    /* Non-exported internal helper function */
    if (strncmp(p, "function", 8) == 0 && isspace((unsigned char)p[8]) &&
        func_count < SL_MAX_FUNCS) {
      p += 8;
      sl_func_t *fn = &funcs[func_count];
      memset(fn, 0, sizeof(*fn));
      fn->exported = false;
      if (!sl_read_ident(&p, fn->name, sizeof(fn->name))) break;
      sl_skip_ws(&p);
      if (*p == '(') p++;
      while (*p && *p != ')') {
        sl_skip_ws(&p);
        if (*p == ')') break;
        if (fn->param_count >= SL_MAX_PARAMS) break;
        sl_param_t *pr = &fn->params[fn->param_count];
        if (!sl_read_ident(&p, pr->name, sizeof(pr->name))) break;
        sl_skip_ws(&p);
        if (*p == ':') { p++; sl_read_ident(&p, pr->ts_type, sizeof(pr->ts_type)); }
        else snprintf(pr->ts_type, sizeof(pr->ts_type), "i64");
        fn->param_count++;
        sl_skip_ws(&p);
        if (*p == ',') p++;
      }
      if (*p == ')') p++;
      sl_skip_ws(&p);
      if (*p == ':') { p++; sl_read_ident(&p, fn->ret_type, sizeof(fn->ret_type)); }
      else snprintf(fn->ret_type, sizeof(fn->ret_type), "i64");
      sl_skip_ws(&p);
      if (*p == '{') {
        p++;
        int depth = 1;
        size_t bn = 0;
        while (*p && depth > 0) {
          if (*p == '{') depth++;
          else if (*p == '}') {
            depth--;
            if (depth == 0) { p++; break; }
          }
          if (bn + 1u < sizeof(fn->body)) fn->body[bn++] = *p;
          p++;
        }
        fn->body[bn] = '\0';
      }
      func_count++;
      continue;
    }
    p++;
  }
  free(src);

  FILE *fp = fopen(out_c_path, "wb");
  if (!fp) {
    fprintf(stderr, "stealify-to-c11: failed to write %s\n", out_c_path);
    return false;
  }

  fprintf(fp, "/* Auto-lowered from StealifyLang (%s) to pure C11 */\n", mts_path);
  fprintf(fp, "#include <stdbool.h>\n#include <stdint.h>\n#include \"b8g-abi.h\"\n\n");
  fprintf(fp, "static const component_api_t *g_api = NULL;\n\n");

  for (uint32_t i = 0; i < const_count; ++i) {
    fprintf(fp, "#undef %s\nstatic const %s %s = (%s)(%s);\n",
            consts[i].name, sl_c_type(consts[i].ts_type), consts[i].name,
            sl_c_type(consts[i].ts_type), consts[i].value_expr);
  }
  fprintf(fp, "\n");

  for (uint32_t i = 0; i < func_count; ++i) {
    const sl_func_t *fn = &funcs[i];
    fprintf(fp, "static %s %s(", sl_c_type(fn->ret_type), fn->name);
    if (fn->param_count == 0) fprintf(fp, "void");
    for (uint32_t j = 0; j < fn->param_count; ++j) {
      fprintf(fp, "%s%s %s", j > 0 ? ", " : "",
              sl_c_type(fn->params[j].ts_type), fn->params[j].name);
    }
    fprintf(fp, ") {");
    sl_emit_body_c11(fp, fn->body);
    fprintf(fp, "}\n\n");

    if (!fn->exported) continue;

    fprintf(fp, "static void sl_wrap_%s(component_args_t *args) {\n", fn->name);
    fprintf(fp, "  if (!g_api) return;\n");
    for (uint32_t j = 0; j < fn->param_count; ++j) {
      fprintf(fp, "  %s p%u = g_api->%s(args, %u);\n",
              sl_c_type(fn->params[j].ts_type), j,
              sl_arg_fn(fn->params[j].ts_type), j);
    }
    fprintf(fp, "  g_api->%s(args, %s(", sl_ret_fn(fn->ret_type), fn->name);
    for (uint32_t j = 0; j < fn->param_count; ++j) {
      fprintf(fp, "%sp%u", j > 0 ? ", " : "", j);
    }
    fprintf(fp, "));\n}\n\n");

    if (fn->param_count > 0) {
      fprintf(fp, "static const component_type_t sl_params_%s[%u] = {",
              fn->name, fn->param_count);
      for (uint32_t j = 0; j < fn->param_count; ++j) {
        fprintf(fp, "%s%s", j > 0 ? ", " : "", sl_abi_tag(fn->params[j].ts_type));
      }
      fprintf(fp, "};\n");
    }
    fprintf(fp, "static const component_fast_call_def_t sl_def_%s = {\n", fn->name);
    fprintf(fp, "  \"%s\", NULL, sl_wrap_%s, %s, %u, %s%s, false\n};\n\n",
            fn->name, fn->name, sl_abi_tag(fn->ret_type), fn->param_count,
            fn->param_count > 0 ? "sl_params_" : "NULL",
            fn->param_count > 0 ? fn->name : "");
  }

  fprintf(fp, "static int sl_mod_init(component_env_t *env, component_module_t *exports, const component_api_t *api) {\n");
  fprintf(fp, "  (void)env;\n  if (!b8g_api_is_compatible(api, 1)) return -1;\n  g_api = api;\n");
  for (uint32_t i = 0; i < const_count; ++i) {
    fprintf(fp, "  api->%s(exports, \"%s\", %s);\n",
            sl_const_fn(consts[i].ts_type), consts[i].name, consts[i].name);
  }
  for (uint32_t i = 0; i < func_count; ++i) {
    if (!funcs[i].exported) continue;
    fprintf(fp, "  api->set_fast_method(exports, &sl_def_%s);\n", funcs[i].name);
  }
  fprintf(fp, "  return 0;\n}\n\n");
  fprintf(fp, "COMPONENT_MODULE(%s, sl_mod_init)\n", mod_name);
  fclose(fp);
  return true;
}

#endif /* HOLO_COMPILER_SRC_STEALIFY_TO_C11_H */
