/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/stealify-to-c11.h - AST -> Freestanding C11 Silicon Bridge.
 *
 * Consumes the shared `stealify-ast.h` AST (zero duplicate parsing!) and emits
 * `-std=c11 -O2 -Wall -Wextra -Wpedantic -Werror` `COMPONENT_MODULE` C11 code
 * using typed `static const` values (zero `#define` macros).
 */
#ifndef HOLO_COMPILER_SRC_STEALIFY_TO_C11_H
#define HOLO_COMPILER_SRC_STEALIFY_TO_C11_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "stealify-ast.h"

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

static const char *sl_c_binop(sl_binop_t op) {
  switch (op) {
    case SL_OP_ADD:  return "+";
    case SL_OP_SUB:  return "-";
    case SL_OP_MUL:  return "*";
    case SL_OP_BAND: return "&";
    case SL_OP_BOR:  return "|";
    case SL_OP_BXOR: return "^";
    case SL_OP_SHL:  return "<<";
    case SL_OP_SHR:  return ">>";
    case SL_OP_EQ:   return "==";
    case SL_OP_NE:   return "!=";
    case SL_OP_LT:   return "<";
    case SL_OP_LE:   return "<=";
    case SL_OP_GT:   return ">";
    case SL_OP_GE:   return ">=";
    case SL_OP_LAND: return "&&";
    case SL_OP_LOR:  return "||";
  }
  return "+";
}

static void sl_c11_emit_expr(FILE *fp, const sl_ast_prog_t *prog, int idx) {
  if (idx < 0 || idx >= prog->expr_count) { fputs("0", fp); return; }
  const sl_expr_t *e = &prog->exprs[idx];
  switch (e->kind) {
    case SL_E_NUM:
      fprintf(fp, "%lldLL", (long long)e->num);
      return;
    case SL_E_VAR:
      fputs(e->name, fp);
      return;
    case SL_E_FIELD:
      fprintf(fp, "%s->%s", e->name, e->field);
      return;
    case SL_E_BIN:
      fputc('(', fp);
      sl_c11_emit_expr(fp, prog, e->left);
      fprintf(fp, " %s ", sl_c_binop(e->op));
      sl_c11_emit_expr(fp, prog, e->right);
      fputc(')', fp);
      return;
    case SL_E_CALL:
      fprintf(fp, "%s(", e->name);
      for (int i = 0; i < e->arg_count; ++i) {
        if (i > 0) fputs(", ", fp);
        sl_c11_emit_expr(fp, prog, e->args[i]);
      }
      fputc(')', fp);
      return;
  }
}

static void sl_c11_emit_stmt(FILE *fp, const sl_ast_prog_t *prog, int idx, bool semi) {
  if (idx < 0 || idx >= prog->stmt_count) return;
  const sl_stmt_t *s = &prog->stmts[idx];
  switch (s->kind) {
    case SL_S_BLOCK:
      fputs("{\n", fp);
      for (int i = 0; i < s->count; ++i) sl_c11_emit_stmt(fp, prog, s->stmts[i], true);
      fputs("}\n", fp);
      return;
    case SL_S_LET:
      fprintf(fp, "  %s %s = (%s)(", sl_c_type(s->ts_type), s->name, sl_c_type(s->ts_type));
      sl_c11_emit_expr(fp, prog, s->init_expr);
      fprintf(fp, ")%s", semi ? ";\n" : "");
      return;
    case SL_S_ASSIGN:
      fprintf(fp, "  %s = ", s->name);
      sl_c11_emit_expr(fp, prog, s->val_expr);
      if (semi) fputs(";\n", fp);
      return;
    case SL_S_FIELD_ASSIGN:
      fprintf(fp, "  %s->%s = ", s->name, s->field);
      sl_c11_emit_expr(fp, prog, s->val_expr);
      if (semi) fputs(";\n", fp);
      return;
    case SL_S_IF:
      fputs("  if (", fp);
      sl_c11_emit_expr(fp, prog, s->cond_expr);
      fputs(") ", fp);
      sl_c11_emit_stmt(fp, prog, s->then_stmt, true);
      if (s->else_stmt >= 0) {
        fputs("  else ", fp);
        sl_c11_emit_stmt(fp, prog, s->else_stmt, true);
      }
      return;
    case SL_S_WHILE:
      fputs("  while (", fp);
      sl_c11_emit_expr(fp, prog, s->cond_expr);
      fputs(") ", fp);
      sl_c11_emit_stmt(fp, prog, s->body_stmt, true);
      return;
    case SL_S_FOR:
      fputs("  for (", fp);
      if (s->init_stmt >= 0) sl_c11_emit_stmt(fp, prog, s->init_stmt, false);
      fputs("; ", fp);
      if (s->cond_expr >= 0) sl_c11_emit_expr(fp, prog, s->cond_expr);
      fputs("; ", fp);
      if (s->step_stmt >= 0) sl_c11_emit_stmt(fp, prog, s->step_stmt, false);
      fputs(") ", fp);
      sl_c11_emit_stmt(fp, prog, s->body_stmt, true);
      return;
    case SL_S_RETURN:
      fputs("  return ", fp);
      if (s->val_expr >= 0) sl_c11_emit_expr(fp, prog, s->val_expr);
      fputs(";\n", fp);
      return;
  }
}

static bool stealify_lower_mts_to_c11(const char *mts_path, const char *mod_name,
                                      const char *out_c_path) {
  sl_ast_prog_t *prog = (sl_ast_prog_t *)calloc(1u, sizeof(sl_ast_prog_t));
  if (!prog) return false;
  if (!sl_parse_mts_file(mts_path, prog)) {
    free(prog);
    return false;
  }

  FILE *fp = fopen(out_c_path, "wb");
  if (!fp) {
    free(prog);
    fprintf(stderr, "stealify-to-c11: failed to write %s\n", out_c_path);
    return false;
  }

  fprintf(fp, "/* Auto-lowered from StealifyLang AST (%s) to pure C11 */\n", mts_path);
  fprintf(fp, "#include <stdbool.h>\n#include <stdint.h>\n#include \"b8g-abi.h\"\n\n");
  fprintf(fp, "static const component_api_t *g_api = NULL;\n\n");

  for (uint32_t i = 0; i < prog->const_count; ++i) {
    const sl_ast_const_t *c = &prog->consts[i];
    fprintf(fp, "#undef %s\nstatic const %s %s = (%s)(%lldLL);\n",
            c->name, sl_c_type(c->ts_type), c->name, sl_c_type(c->ts_type),
            (long long)c->val);
  }
  fprintf(fp, "\n");

  for (uint32_t i = 0; i < prog->func_count; ++i) {
    const sl_ast_func_t *fn = &prog->funcs[i];
    fprintf(fp, "static %s %s(", sl_c_type(fn->ret_type), fn->name);
    if (fn->param_count == 0) fprintf(fp, "void");
    for (uint32_t j = 0; j < fn->param_count; ++j) {
      fprintf(fp, "%s%s %s", j > 0 ? ", " : "",
              sl_c_type(fn->params[j].ts_type), fn->params[j].name);
    }
    fprintf(fp, ") ");
    sl_c11_emit_stmt(fp, prog, fn->body_stmt, true);
    fprintf(fp, "\n");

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
  for (uint32_t i = 0; i < prog->const_count; ++i) {
    if (!prog->consts[i].exported) continue;
    fprintf(fp, "  api->%s(exports, \"%s\", %s);\n",
            sl_const_fn(prog->consts[i].ts_type), prog->consts[i].name, prog->consts[i].name);
  }
  for (uint32_t i = 0; i < prog->func_count; ++i) {
    if (!prog->funcs[i].exported) continue;
    fprintf(fp, "  api->set_fast_method(exports, &sl_def_%s);\n", prog->funcs[i].name);
  }
  fprintf(fp, "  return 0;\n}\n\n");
  fprintf(fp, "COMPONENT_MODULE(%s, sl_mod_init)\n", mod_name);
  fclose(fp);
  free(prog);
  return true;
}

#endif /* HOLO_COMPILER_SRC_STEALIFY_TO_C11_H */
