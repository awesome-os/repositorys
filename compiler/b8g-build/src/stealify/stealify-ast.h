/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/stealify-ast.h - Self-contained C11 recursive-descent lexer & AST parser
 * for StealifyLang (.mts) source files.
 */
#pragma once

#include "host-util.h"

enum {
  SL_AST_MAX_CONSTS = 256,
  SL_AST_MAX_FUNCS = 64,
  SL_AST_MAX_PARAMS = 16,
  SL_AST_MAX_STRUCTS = 32,
  SL_AST_MAX_FIELDS = 16,
  SL_AST_MAX_EXPRS = 1024,
  SL_AST_MAX_STMTS = 512,
  SL_AST_MAX_BLOCK_STMTS = 64,
  SL_AST_MAX_CALL_ARGS = 8
};

typedef enum {
  SL_E_NUM = 0,
  SL_E_VAR,
  SL_E_BIN,
  SL_E_CALL,
  SL_E_FIELD,
  SL_E_STR
} sl_expr_kind_t;

typedef enum {
  SL_OP_ADD = 0,
  SL_OP_SUB,
  SL_OP_MUL,
  SL_OP_BAND,
  SL_OP_BOR,
  SL_OP_BXOR,
  SL_OP_SHL,
  SL_OP_SHR,
  SL_OP_EQ,
  SL_OP_NE,
  SL_OP_LT,
  SL_OP_LE,
  SL_OP_GT,
  SL_OP_GE,
  SL_OP_LAND,
  SL_OP_LOR
} sl_binop_t;

typedef struct {
  int kind;
  int64_t num;
  char name[64];
  char field[64];
  char str_val[128];
  uint32_t str_len;
  sl_binop_t op;
  int left;
  int right;
  int args[SL_AST_MAX_CALL_ARGS];
  int arg_count;
} sl_expr_t;

typedef enum {
  SL_S_BLOCK = 0,
  SL_S_LET,
  SL_S_ASSIGN,
  SL_S_FIELD_ASSIGN,
  SL_S_IF,
  SL_S_WHILE,
  SL_S_FOR,
  SL_S_RETURN,
  SL_S_EXPR
} sl_stmt_kind_t;

typedef struct {
  int kind;
  int stmts[SL_AST_MAX_BLOCK_STMTS];
  int count;
  char name[64];
  char field[64];
  char ts_type[16];
  int init_expr;
  int val_expr;
  int cond_expr;
  int then_stmt;
  int else_stmt;
  int init_stmt;
  int step_stmt;
  int body_stmt;
} sl_stmt_t;

typedef struct {
  char name[64];
  char ts_type[16];
  int64_t val;
  bool exported;
} sl_ast_const_t;

typedef struct {
  char name[64];
  char ts_type[16];
} sl_ast_param_t;

typedef struct {
  char name[64];
  char ret_type[16];
  sl_ast_param_t params[SL_AST_MAX_PARAMS];
  uint32_t param_count;
  bool exported;
  int body_stmt;
} sl_ast_func_t;

typedef struct {
  char name[64];
  char ts_type[16];
  uint32_t offset; /* 8-byte stride: 0, 8, 16, ... for 64-bit CLD/CST */
} sl_ast_field_t;

typedef struct {
  char name[64];
  sl_ast_field_t fields[SL_AST_MAX_FIELDS];
  uint32_t field_count;
  uint32_t byte_size;
} sl_ast_struct_t;

typedef struct {
  sl_ast_const_t consts[SL_AST_MAX_CONSTS];
  uint32_t const_count;
  sl_ast_func_t funcs[SL_AST_MAX_FUNCS];
  uint32_t func_count;
  sl_ast_struct_t structs[SL_AST_MAX_STRUCTS];
  uint32_t struct_count;
  sl_expr_t exprs[SL_AST_MAX_EXPRS];
  int expr_count;
  sl_stmt_t stmts[SL_AST_MAX_STMTS];
  int stmt_count;
} sl_ast_prog_t;

/* ---- Lexer ---- */

typedef enum {
  SL_T_EOF = 0,
  SL_T_IDENT,
  SL_T_NUM,
  SL_T_STR,
  SL_T_KW_IMPORT,
  SL_T_KW_EXPORT,
  SL_T_KW_CONST,
  SL_T_KW_INTERFACE,
  SL_T_KW_FUNCTION,
  SL_T_KW_LET,
  SL_T_KW_IF,
  SL_T_KW_ELSE,
  SL_T_KW_WHILE,
  SL_T_KW_FOR,
  SL_T_KW_RETURN,
  SL_T_KW_TRUE,
  SL_T_KW_FALSE,
  SL_T_LPAREN,
  SL_T_RPAREN,
  SL_T_LBRACE,
  SL_T_RBRACE,
  SL_T_COLON,
  SL_T_SEMI,
  SL_T_COMMA,
  SL_T_DOT,
  SL_T_ASSIGN,
  SL_T_PLUS,
  SL_T_MINUS,
  SL_T_STAR,
  SL_T_BAND,
  SL_T_BOR,
  SL_T_BXOR,
  SL_T_SHL,
  SL_T_SHR,
  SL_T_EQ,
  SL_T_NE,
  SL_T_LT,
  SL_T_LE,
  SL_T_GT,
  SL_T_GE,
  SL_T_LAND,
  SL_T_LOR,
  SL_T_ERROR
} sl_tok_kind_t;

typedef struct {
  sl_tok_kind_t kind;
  char text[128];
  uint32_t text_len;
  int64_t num;
} sl_tok_t;

typedef struct {
  const char *src;
  size_t pos;
  sl_tok_t cur;
  sl_ast_prog_t *prog;
  bool error;
} sl_ast_parser_t;

static void sl_ast_skip_ws_and_comments(sl_ast_parser_t *p) {
  for (;;) {
    char c = p->src[p->pos];
    if (c == '\0') {
      return;
    }
    if (isspace((unsigned char)c)) {
      p->pos++;
    } else if (c == '/' && p->src[p->pos + 1u] == '/') {
      p->pos += 2u;
      while (p->src[p->pos] != '\0' && p->src[p->pos] != '\n') {
        p->pos++;
      }
    } else if (c == '/' && p->src[p->pos + 1u] == '*') {
      p->pos += 2u;
      while (p->src[p->pos] != '\0' &&
             !(p->src[p->pos] == '*' && p->src[p->pos + 1u] == '/')) {
        p->pos++;
      }
      if (p->src[p->pos] == '*' && p->src[p->pos + 1u] == '/') {
        p->pos += 2u;
      }
    } else {
      return;
    }
  }
}

static void sl_ast_next_tok(sl_ast_parser_t *p) {
  sl_ast_skip_ws_and_comments(p);
  memset(&p->cur, 0, sizeof(p->cur));

  char c = p->src[p->pos];
  if (c == '\0') {
    p->cur.kind = SL_T_EOF;
    return;
  }

  /* Identifier or keyword */
  if (isalpha((unsigned char)c) || c == '_') {
    size_t n = 0;
    while (isalnum((unsigned char)p->src[p->pos]) || p->src[p->pos] == '_') {
      if (n + 1u < sizeof(p->cur.text)) {
        p->cur.text[n++] = p->src[p->pos];
      }
      p->pos++;
    }
    p->cur.text[n] = '\0';

    if (strcmp(p->cur.text, "import") == 0) p->cur.kind = SL_T_KW_IMPORT;
    else if (strcmp(p->cur.text, "export") == 0) p->cur.kind = SL_T_KW_EXPORT;
    else if (strcmp(p->cur.text, "const") == 0) p->cur.kind = SL_T_KW_CONST;
    else if (strcmp(p->cur.text, "interface") == 0) p->cur.kind = SL_T_KW_INTERFACE;
    else if (strcmp(p->cur.text, "function") == 0) p->cur.kind = SL_T_KW_FUNCTION;
    else if (strcmp(p->cur.text, "let") == 0) p->cur.kind = SL_T_KW_LET;
    else if (strcmp(p->cur.text, "if") == 0) p->cur.kind = SL_T_KW_IF;
    else if (strcmp(p->cur.text, "else") == 0) p->cur.kind = SL_T_KW_ELSE;
    else if (strcmp(p->cur.text, "while") == 0) p->cur.kind = SL_T_KW_WHILE;
    else if (strcmp(p->cur.text, "for") == 0) p->cur.kind = SL_T_KW_FOR;
    else if (strcmp(p->cur.text, "return") == 0) p->cur.kind = SL_T_KW_RETURN;
    else if (strcmp(p->cur.text, "true") == 0) p->cur.kind = SL_T_KW_TRUE;
    else if (strcmp(p->cur.text, "false") == 0) p->cur.kind = SL_T_KW_FALSE;
    else p->cur.kind = SL_T_IDENT;
    return;
  }

  /* Integer literal (hex 0x... or decimal) */
  if (isdigit((unsigned char)c)) {
    const char *start = p->src + p->pos;
    char *end = NULL;
    unsigned long long v = 0;
    if (c == '0' && (p->src[p->pos + 1u] == 'x' || p->src[p->pos + 1u] == 'X')) {
      v = strtoull(start, &end, 16);
    } else {
      v = strtoull(start, &end, 10);
    }
    p->pos = (size_t)(end - p->src);
    p->cur.kind = SL_T_NUM;
    p->cur.num = (int64_t)v;
    return;
  }

  /* String literal (supports \n, \r, \t, \\, \", \', \xHH) */
  if (c == '\'' || c == '"') {
    char quote = c;
    p->pos++;
    size_t n = 0;
    while (p->src[p->pos] != '\0' && p->src[p->pos] != quote) {
      char ch = p->src[p->pos++];
      if (ch == '\\' && p->src[p->pos] != '\0') {
        char esc = p->src[p->pos++];
        if (esc == 'n') ch = '\n';
        else if (esc == 'r') ch = '\r';
        else if (esc == 't') ch = '\t';
        else if (esc == '\\') ch = '\\';
        else if (esc == '"') ch = '"';
        else if (esc == '\'') ch = '\'';
        else if (esc == 'x' && isxdigit((unsigned char)p->src[p->pos]) &&
                 isxdigit((unsigned char)p->src[p->pos + 1u])) {
          char hex[3] = { p->src[p->pos], p->src[p->pos + 1u], '\0' };
          ch = (char)(unsigned char)strtoul(hex, NULL, 16);
          p->pos += 2u;
        } else {
          ch = esc;
        }
      }
      if (n + 1u < sizeof(p->cur.text)) {
        p->cur.text[n++] = ch;
      }
    }
    if (p->src[p->pos] == quote) {
      p->pos++;
    }
    p->cur.text[n] = '\0';
    p->cur.text_len = (uint32_t)n;
    p->cur.kind = SL_T_STR;
    return;
  }

  /* Multi-char operators */
  if (c == '=' && p->src[p->pos + 1u] == '=' && p->src[p->pos + 2u] == '=') {
    p->pos += 3u;
    p->cur.kind = SL_T_EQ;
    return;
  }
  if (c == '!' && p->src[p->pos + 1u] == '=' && p->src[p->pos + 2u] == '=') {
    p->pos += 3u;
    p->cur.kind = SL_T_NE;
    return;
  }
  if (c == '=' && p->src[p->pos + 1u] == '=') {
    p->pos += 2u;
    p->cur.kind = SL_T_EQ;
    return;
  }
  if (c == '!' && p->src[p->pos + 1u] == '=') {
    p->pos += 2u;
    p->cur.kind = SL_T_NE;
    return;
  }
  if (c == '&' && p->src[p->pos + 1u] == '&') {
    p->pos += 2u;
    p->cur.kind = SL_T_LAND;
    return;
  }
  if (c == '|' && p->src[p->pos + 1u] == '|') {
    p->pos += 2u;
    p->cur.kind = SL_T_LOR;
    return;
  }
  if (c == '<' && p->src[p->pos + 1u] == '<') {
    p->pos += 2u;
    p->cur.kind = SL_T_SHL;
    return;
  }
  if (c == '>' && p->src[p->pos + 1u] == '>') {
    p->pos += 2u;
    p->cur.kind = SL_T_SHR;
    return;
  }
  if (c == '<' && p->src[p->pos + 1u] == '=') {
    p->pos += 2u;
    p->cur.kind = SL_T_LE;
    return;
  }
  if (c == '>' && p->src[p->pos + 1u] == '=') {
    p->pos += 2u;
    p->cur.kind = SL_T_GE;
    return;
  }

  /* Single-char punctuation & operators */
  p->pos++;
  switch (c) {
    case '(': p->cur.kind = SL_T_LPAREN; break;
    case ')': p->cur.kind = SL_T_RPAREN; break;
    case '{': p->cur.kind = SL_T_LBRACE; break;
    case '}': p->cur.kind = SL_T_RBRACE; break;
    case ':': p->cur.kind = SL_T_COLON; break;
    case ';': p->cur.kind = SL_T_SEMI; break;
    case ',': p->cur.kind = SL_T_COMMA; break;
    case '.': p->cur.kind = SL_T_DOT; break;
    case '=': p->cur.kind = SL_T_ASSIGN; break;
    case '+': p->cur.kind = SL_T_PLUS; break;
    case '-': p->cur.kind = SL_T_MINUS; break;
    case '*': p->cur.kind = SL_T_STAR; break;
    case '&': p->cur.kind = SL_T_BAND; break;
    case '|': p->cur.kind = SL_T_BOR; break;
    case '^': p->cur.kind = SL_T_BXOR; break;
    case '<': p->cur.kind = SL_T_LT; break;
    case '>': p->cur.kind = SL_T_GT; break;
    default:
      p->cur.kind = SL_T_ERROR;
      p->error = true;
      break;
  }
}

static bool sl_ast_expect(sl_ast_parser_t *p, sl_tok_kind_t k) {
  if (p->cur.kind != k) {
    p->error = true;
    return false;
  }
  sl_ast_next_tok(p);
  return true;
}

/* ---- AST Node Allocators ---- */

static int sl_ast_alloc_expr(sl_ast_parser_t *p, sl_expr_kind_t kind) {
  if (p->prog->expr_count >= SL_AST_MAX_EXPRS) {
    p->error = true;
    return -1;
  }
  int id = p->prog->expr_count++;
  sl_expr_t *e = &p->prog->exprs[id];
  memset(e, 0, sizeof(*e));
  e->kind = kind;
  e->left = -1;
  e->right = -1;
  return id;
}

static int sl_ast_alloc_stmt(sl_ast_parser_t *p, sl_stmt_kind_t kind) {
  if (p->prog->stmt_count >= SL_AST_MAX_STMTS) {
    p->error = true;
    return -1;
  }
  int id = p->prog->stmt_count++;
  sl_stmt_t *s = &p->prog->stmts[id];
  memset(s, 0, sizeof(*s));
  s->kind = kind;
  s->init_expr = -1;
  s->val_expr = -1;
  s->cond_expr = -1;
  s->then_stmt = -1;
  s->else_stmt = -1;
  s->init_stmt = -1;
  s->step_stmt = -1;
  s->body_stmt = -1;
  return id;
}

static int sl_ast_make_bin(sl_ast_parser_t *p, sl_binop_t op, int left, int right) {
  if (left < 0 || right < 0) {
    p->error = true;
    return -1;
  }
  int id = sl_ast_alloc_expr(p, SL_E_BIN);
  if (id < 0) return -1;
  p->prog->exprs[id].op = op;
  p->prog->exprs[id].left = left;
  p->prog->exprs[id].right = right;
  return id;
}

/* ---- Expression Parser (Precedence Climbing / Recursive Descent) ---- */
/* Precedence: || < && < | < ^ < & < === !== < < <= > >= < + - < * < primary/call */

static int sl_ast_parse_expr(sl_ast_parser_t *p);

static int sl_ast_parse_primary(sl_ast_parser_t *p) {
  if (p->error) return -1;

  if (p->cur.kind == SL_T_STR) {
    int id = sl_ast_alloc_expr(p, SL_E_STR);
    if (id >= 0) {
      uint32_t n = p->cur.text_len;
      if (n >= sizeof(p->prog->exprs[id].str_val)) {
        n = (uint32_t)(sizeof(p->prog->exprs[id].str_val) - 1u);
      }
      memcpy(p->prog->exprs[id].str_val, p->cur.text, n);
      p->prog->exprs[id].str_val[n] = '\0';
      p->prog->exprs[id].str_len = n;
    }
    sl_ast_next_tok(p);
    return id;
  }

  if (p->cur.kind == SL_T_NUM) {
    int64_t val = p->cur.num;
    sl_ast_next_tok(p);
    int id = sl_ast_alloc_expr(p, SL_E_NUM);
    if (id >= 0) p->prog->exprs[id].num = val;
    return id;
  }

  if (p->cur.kind == SL_T_KW_TRUE || p->cur.kind == SL_T_KW_FALSE) {
    int64_t val = (p->cur.kind == SL_T_KW_TRUE) ? 1 : 0;
    sl_ast_next_tok(p);
    int id = sl_ast_alloc_expr(p, SL_E_NUM);
    if (id >= 0) p->prog->exprs[id].num = val;
    return id;
  }

  if (p->cur.kind == SL_T_MINUS) {
    sl_ast_next_tok(p);
    if (p->cur.kind == SL_T_NUM) {
      int64_t val = -p->cur.num;
      sl_ast_next_tok(p);
      int id = sl_ast_alloc_expr(p, SL_E_NUM);
      if (id >= 0) p->prog->exprs[id].num = val;
      return id;
    }
    int rhs = sl_ast_parse_primary(p);
    int zero = sl_ast_alloc_expr(p, SL_E_NUM);
    if (zero >= 0) p->prog->exprs[zero].num = 0;
    return sl_ast_make_bin(p, SL_OP_SUB, zero, rhs);
  }

  if (p->cur.kind == SL_T_LPAREN) {
    sl_ast_next_tok(p);
    int inner = sl_ast_parse_expr(p);
    if (!sl_ast_expect(p, SL_T_RPAREN)) return -1;
    return inner;
  }

  if (p->cur.kind == SL_T_IDENT) {
    char ident[64];
    snprintf(ident, sizeof(ident), "%s", p->cur.text);
    sl_ast_next_tok(p);

    if (p->cur.kind == SL_T_LPAREN) {
      sl_ast_next_tok(p);
      int id = sl_ast_alloc_expr(p, SL_E_CALL);
      if (id < 0) return -1;
      snprintf(p->prog->exprs[id].name, sizeof(p->prog->exprs[id].name), "%s", ident);
      while (p->cur.kind != SL_T_RPAREN && p->cur.kind != SL_T_EOF && !p->error) {
        int arg = sl_ast_parse_expr(p);
        if (arg < 0) return -1;
        if (p->prog->exprs[id].arg_count >= SL_AST_MAX_CALL_ARGS) {
          p->error = true;
          return -1;
        }
        p->prog->exprs[id].args[p->prog->exprs[id].arg_count++] = arg;
        if (p->cur.kind == SL_T_COMMA) {
          sl_ast_next_tok(p);
        } else {
          break;
        }
      }
      if (!sl_ast_expect(p, SL_T_RPAREN)) return -1;
      return id;
    }

    if (p->cur.kind == SL_T_DOT) {
      sl_ast_next_tok(p);
      if (p->cur.kind != SL_T_IDENT) {
        p->error = true;
        return -1;
      }
      int id = sl_ast_alloc_expr(p, SL_E_FIELD);
      if (id < 0) return -1;
      snprintf(p->prog->exprs[id].name, sizeof(p->prog->exprs[id].name), "%s", ident);
      snprintf(p->prog->exprs[id].field, sizeof(p->prog->exprs[id].field), "%s", p->cur.text);
      sl_ast_next_tok(p);
      return id;
    }

    int id = sl_ast_alloc_expr(p, SL_E_VAR);
    if (id >= 0) {
      snprintf(p->prog->exprs[id].name, sizeof(p->prog->exprs[id].name), "%s", ident);
    }
    return id;
  }

  p->error = true;
  return -1;
}

static int sl_ast_parse_mul(sl_ast_parser_t *p) {
  int left = sl_ast_parse_primary(p);
  while (!p->error && p->cur.kind == SL_T_STAR) {
    sl_ast_next_tok(p);
    int right = sl_ast_parse_primary(p);
    left = sl_ast_make_bin(p, SL_OP_MUL, left, right);
  }
  return left;
}

static int sl_ast_parse_add(sl_ast_parser_t *p) {
  int left = sl_ast_parse_mul(p);
  while (!p->error && (p->cur.kind == SL_T_PLUS || p->cur.kind == SL_T_MINUS)) {
    sl_binop_t op = (p->cur.kind == SL_T_PLUS) ? SL_OP_ADD : SL_OP_SUB;
    sl_ast_next_tok(p);
    int right = sl_ast_parse_mul(p);
    left = sl_ast_make_bin(p, op, left, right);
  }
  return left;
}

static int sl_ast_parse_shift(sl_ast_parser_t *p) {
  int left = sl_ast_parse_add(p);
  while (!p->error && (p->cur.kind == SL_T_SHL || p->cur.kind == SL_T_SHR)) {
    sl_binop_t op = (p->cur.kind == SL_T_SHL) ? SL_OP_SHL : SL_OP_SHR;
    sl_ast_next_tok(p);
    int right = sl_ast_parse_add(p);
    left = sl_ast_make_bin(p, op, left, right);
  }
  return left;
}

static int sl_ast_parse_rel(sl_ast_parser_t *p) {
  int left = sl_ast_parse_shift(p);
  while (!p->error && (p->cur.kind == SL_T_LT || p->cur.kind == SL_T_LE ||
                       p->cur.kind == SL_T_GT || p->cur.kind == SL_T_GE)) {
    sl_binop_t op = SL_OP_LT;
    if (p->cur.kind == SL_T_LE) op = SL_OP_LE;
    else if (p->cur.kind == SL_T_GT) op = SL_OP_GT;
    else if (p->cur.kind == SL_T_GE) op = SL_OP_GE;
    sl_ast_next_tok(p);
    int right = sl_ast_parse_shift(p);
    left = sl_ast_make_bin(p, op, left, right);
  }
  return left;
}

static int sl_ast_parse_eq(sl_ast_parser_t *p) {
  int left = sl_ast_parse_rel(p);
  while (!p->error && (p->cur.kind == SL_T_EQ || p->cur.kind == SL_T_NE)) {
    sl_binop_t op = (p->cur.kind == SL_T_EQ) ? SL_OP_EQ : SL_OP_NE;
    sl_ast_next_tok(p);
    int right = sl_ast_parse_rel(p);
    left = sl_ast_make_bin(p, op, left, right);
  }
  return left;
}

static int sl_ast_parse_band(sl_ast_parser_t *p) {
  int left = sl_ast_parse_eq(p);
  while (!p->error && p->cur.kind == SL_T_BAND) {
    sl_ast_next_tok(p);
    int right = sl_ast_parse_eq(p);
    left = sl_ast_make_bin(p, SL_OP_BAND, left, right);
  }
  return left;
}

static int sl_ast_parse_bxor(sl_ast_parser_t *p) {
  int left = sl_ast_parse_band(p);
  while (!p->error && p->cur.kind == SL_T_BXOR) {
    sl_ast_next_tok(p);
    int right = sl_ast_parse_band(p);
    left = sl_ast_make_bin(p, SL_OP_BXOR, left, right);
  }
  return left;
}

static int sl_ast_parse_bor(sl_ast_parser_t *p) {
  int left = sl_ast_parse_bxor(p);
  while (!p->error && p->cur.kind == SL_T_BOR) {
    sl_ast_next_tok(p);
    int right = sl_ast_parse_bxor(p);
    left = sl_ast_make_bin(p, SL_OP_BOR, left, right);
  }
  return left;
}

static int sl_ast_parse_land(sl_ast_parser_t *p) {
  int left = sl_ast_parse_bor(p);
  while (!p->error && p->cur.kind == SL_T_LAND) {
    sl_ast_next_tok(p);
    int right = sl_ast_parse_bor(p);
    left = sl_ast_make_bin(p, SL_OP_LAND, left, right);
  }
  return left;
}

static int sl_ast_parse_lor(sl_ast_parser_t *p) {
  int left = sl_ast_parse_land(p);
  while (!p->error && p->cur.kind == SL_T_LOR) {
    sl_ast_next_tok(p);
    int right = sl_ast_parse_land(p);
    left = sl_ast_make_bin(p, SL_OP_LOR, left, right);
  }
  return left;
}

static int sl_ast_parse_expr(sl_ast_parser_t *p) {
  return sl_ast_parse_lor(p);
}

/* ---- Statement Parser ---- */

static int sl_ast_parse_stmt(sl_ast_parser_t *p);

static int sl_ast_parse_let_no_semi(sl_ast_parser_t *p) {
  if (!sl_ast_expect(p, SL_T_KW_LET)) return -1;
  if (p->cur.kind != SL_T_IDENT) {
    p->error = true;
    return -1;
  }
  int id = sl_ast_alloc_stmt(p, SL_S_LET);
  if (id < 0) return -1;
  snprintf(p->prog->stmts[id].name, sizeof(p->prog->stmts[id].name), "%s", p->cur.text);
  sl_ast_next_tok(p);

  if (p->cur.kind == SL_T_COLON) {
    sl_ast_next_tok(p);
    if (p->cur.kind != SL_T_IDENT) {
      p->error = true;
      return -1;
    }
    snprintf(p->prog->stmts[id].ts_type, sizeof(p->prog->stmts[id].ts_type), "%s", p->cur.text);
    sl_ast_next_tok(p);
  } else {
    snprintf(p->prog->stmts[id].ts_type, sizeof(p->prog->stmts[id].ts_type), "i64");
  }

  if (!sl_ast_expect(p, SL_T_ASSIGN)) return -1;
  int init = sl_ast_parse_expr(p);
  if (init < 0) return -1;
  p->prog->stmts[id].init_expr = init;
  return id;
}

static int sl_ast_parse_assign_no_semi(sl_ast_parser_t *p) {
  if (p->cur.kind != SL_T_IDENT) {
    p->error = true;
    return -1;
  }
  char obj[64];
  snprintf(obj, sizeof(obj), "%s", p->cur.text);
  sl_ast_next_tok(p);

  if (p->cur.kind == SL_T_DOT) {
    sl_ast_next_tok(p);
    if (p->cur.kind != SL_T_IDENT) {
      p->error = true;
      return -1;
    }
    int id = sl_ast_alloc_stmt(p, SL_S_FIELD_ASSIGN);
    if (id < 0) return -1;
    snprintf(p->prog->stmts[id].name, sizeof(p->prog->stmts[id].name), "%s", obj);
    snprintf(p->prog->stmts[id].field, sizeof(p->prog->stmts[id].field), "%s", p->cur.text);
    sl_ast_next_tok(p);

    if (!sl_ast_expect(p, SL_T_ASSIGN)) return -1;
    int val = sl_ast_parse_expr(p);
    if (val < 0) return -1;
    p->prog->stmts[id].val_expr = val;
    return id;
  }

  int id = sl_ast_alloc_stmt(p, SL_S_ASSIGN);
  if (id < 0) return -1;
  snprintf(p->prog->stmts[id].name, sizeof(p->prog->stmts[id].name), "%s", obj);

  if (!sl_ast_expect(p, SL_T_ASSIGN)) return -1;
  int val = sl_ast_parse_expr(p);
  if (val < 0) return -1;
  p->prog->stmts[id].val_expr = val;
  return id;
}

static int sl_ast_parse_block(sl_ast_parser_t *p) {
  if (!sl_ast_expect(p, SL_T_LBRACE)) return -1;
  int id = sl_ast_alloc_stmt(p, SL_S_BLOCK);
  if (id < 0) return -1;

  while (p->cur.kind != SL_T_RBRACE && p->cur.kind != SL_T_EOF && !p->error) {
    int child = sl_ast_parse_stmt(p);
    if (child < 0) return -1;
    if (p->prog->stmts[id].count >= SL_AST_MAX_BLOCK_STMTS) {
      p->error = true;
      return -1;
    }
    p->prog->stmts[id].stmts[p->prog->stmts[id].count++] = child;
  }
  if (!sl_ast_expect(p, SL_T_RBRACE)) return -1;
  return id;
}

static int sl_ast_parse_stmt(sl_ast_parser_t *p) {
  if (p->error) return -1;

  if (p->cur.kind == SL_T_LBRACE) {
    return sl_ast_parse_block(p);
  }

  if (p->cur.kind == SL_T_KW_LET) {
    int id = sl_ast_parse_let_no_semi(p);
    if (id < 0) return -1;
    if (!sl_ast_expect(p, SL_T_SEMI)) return -1;
    return id;
  }

  if (p->cur.kind == SL_T_KW_IF) {
    sl_ast_next_tok(p);
    if (!sl_ast_expect(p, SL_T_LPAREN)) return -1;
    int cond = sl_ast_parse_expr(p);
    if (cond < 0 || !sl_ast_expect(p, SL_T_RPAREN)) return -1;
    int then_s = sl_ast_parse_stmt(p);
    if (then_s < 0) return -1;
    int else_s = -1;
    if (p->cur.kind == SL_T_KW_ELSE) {
      sl_ast_next_tok(p);
      else_s = sl_ast_parse_stmt(p);
      if (else_s < 0) return -1;
    }
    int id = sl_ast_alloc_stmt(p, SL_S_IF);
    if (id < 0) return -1;
    p->prog->stmts[id].cond_expr = cond;
    p->prog->stmts[id].then_stmt = then_s;
    p->prog->stmts[id].else_stmt = else_s;
    return id;
  }

  if (p->cur.kind == SL_T_KW_WHILE) {
    sl_ast_next_tok(p);
    if (!sl_ast_expect(p, SL_T_LPAREN)) return -1;
    int cond = sl_ast_parse_expr(p);
    if (cond < 0 || !sl_ast_expect(p, SL_T_RPAREN)) return -1;
    int body = sl_ast_parse_stmt(p);
    if (body < 0) return -1;
    int id = sl_ast_alloc_stmt(p, SL_S_WHILE);
    if (id < 0) return -1;
    p->prog->stmts[id].cond_expr = cond;
    p->prog->stmts[id].body_stmt = body;
    return id;
  }

  if (p->cur.kind == SL_T_KW_FOR) {
    sl_ast_next_tok(p);
    if (!sl_ast_expect(p, SL_T_LPAREN)) return -1;

    int init_s = -1;
    if (p->cur.kind == SL_T_KW_LET) {
      init_s = sl_ast_parse_let_no_semi(p);
      if (init_s < 0) return -1;
    } else if (p->cur.kind == SL_T_IDENT) {
      init_s = sl_ast_parse_assign_no_semi(p);
      if (init_s < 0) return -1;
    }
    if (!sl_ast_expect(p, SL_T_SEMI)) return -1;

    int cond = -1;
    if (p->cur.kind != SL_T_SEMI) {
      cond = sl_ast_parse_expr(p);
      if (cond < 0) return -1;
    }
    if (!sl_ast_expect(p, SL_T_SEMI)) return -1;

    int step_s = -1;
    if (p->cur.kind != SL_T_RPAREN) {
      step_s = sl_ast_parse_assign_no_semi(p);
      if (step_s < 0) return -1;
    }
    if (!sl_ast_expect(p, SL_T_RPAREN)) return -1;

    int body = sl_ast_parse_stmt(p);
    if (body < 0) return -1;

    int id = sl_ast_alloc_stmt(p, SL_S_FOR);
    if (id < 0) return -1;
    p->prog->stmts[id].init_stmt = init_s;
    p->prog->stmts[id].cond_expr = cond;
    p->prog->stmts[id].step_stmt = step_s;
    p->prog->stmts[id].body_stmt = body;
    return id;
  }

  if (p->cur.kind == SL_T_KW_RETURN) {
    sl_ast_next_tok(p);
    int val = -1;
    if (p->cur.kind != SL_T_SEMI) {
      val = sl_ast_parse_expr(p);
      if (val < 0) return -1;
    }
    if (!sl_ast_expect(p, SL_T_SEMI)) return -1;
    int id = sl_ast_alloc_stmt(p, SL_S_RETURN);
    if (id < 0) return -1;
    p->prog->stmts[id].val_expr = val;
    return id;
  }

  if (p->cur.kind == SL_T_IDENT) {
    size_t saved_pos = p->pos;
    sl_tok_t saved_cur = p->cur;
    sl_ast_next_tok(p);
    if (p->cur.kind == SL_T_LPAREN) {
      p->pos = saved_pos;
      p->cur = saved_cur;
      int expr = sl_ast_parse_expr(p);
      if (expr < 0) return -1;
      if (!sl_ast_expect(p, SL_T_SEMI)) return -1;
      int id = sl_ast_alloc_stmt(p, SL_S_EXPR);
      if (id < 0) return -1;
      p->prog->stmts[id].val_expr = expr;
      return id;
    }
    p->pos = saved_pos;
    p->cur = saved_cur;
    int id = sl_ast_parse_assign_no_semi(p);
    if (id < 0) return -1;
    if (!sl_ast_expect(p, SL_T_SEMI)) return -1;
    return id;
  }

  p->error = true;
  return -1;
}

/* ---- Top-Level Declarations ---- */

static bool sl_ast_parse_const_decl(sl_ast_parser_t *p) {
  if (!sl_ast_expect(p, SL_T_KW_CONST)) return false;
  if (p->prog->const_count >= SL_AST_MAX_CONSTS || p->cur.kind != SL_T_IDENT) {
    p->error = true;
    return false;
  }
  sl_ast_const_t *c = &p->prog->consts[p->prog->const_count++];
  memset(c, 0, sizeof(*c));
  snprintf(c->name, sizeof(c->name), "%s", p->cur.text);
  sl_ast_next_tok(p);

  if (p->cur.kind == SL_T_COLON) {
    sl_ast_next_tok(p);
    if (p->cur.kind != SL_T_IDENT) {
      p->error = true;
      return false;
    }
    snprintf(c->ts_type, sizeof(c->ts_type), "%s", p->cur.text);
    sl_ast_next_tok(p);
  } else {
    snprintf(c->ts_type, sizeof(c->ts_type), "i64");
  }

  if (!sl_ast_expect(p, SL_T_ASSIGN)) return false;

  bool neg = false;
  if (p->cur.kind == SL_T_MINUS) {
    neg = true;
    sl_ast_next_tok(p);
  }
  if (p->cur.kind == SL_T_NUM) {
    c->val = neg ? -p->cur.num : p->cur.num;
    sl_ast_next_tok(p);
  } else if (!neg && (p->cur.kind == SL_T_KW_TRUE || p->cur.kind == SL_T_KW_FALSE)) {
    c->val = (p->cur.kind == SL_T_KW_TRUE) ? 1 : 0;
    sl_ast_next_tok(p);
  } else if (!neg && p->cur.kind == SL_T_IDENT) {
    bool found_ref = false;
    for (uint32_t i = 0; i + 1u < p->prog->const_count; ++i) {
      if (strcmp(p->prog->consts[i].name, p->cur.text) == 0) {
        c->val = p->prog->consts[i].val;
        found_ref = true;
        break;
      }
    }
    if (!found_ref) { p->error = true; return false; }
    sl_ast_next_tok(p);
  } else {
    p->error = true;
    return false;
  }

  return sl_ast_expect(p, SL_T_SEMI);
}

static bool sl_ast_parse_interface_decl(sl_ast_parser_t *p) {
  if (!sl_ast_expect(p, SL_T_KW_INTERFACE)) return false;
  if (p->prog->struct_count >= SL_AST_MAX_STRUCTS || p->cur.kind != SL_T_IDENT) {
    p->error = true;
    return false;
  }
  sl_ast_struct_t *st = &p->prog->structs[p->prog->struct_count++];
  memset(st, 0, sizeof(*st));
  snprintf(st->name, sizeof(st->name), "%s", p->cur.text);
  sl_ast_next_tok(p);

  if (!sl_ast_expect(p, SL_T_LBRACE)) return false;
  while (p->cur.kind != SL_T_RBRACE && p->cur.kind != SL_T_EOF && !p->error) {
    if (st->field_count >= SL_AST_MAX_FIELDS || p->cur.kind != SL_T_IDENT) {
      p->error = true;
      return false;
    }
    uint32_t idx = st->field_count++;
    sl_ast_field_t *f = &st->fields[idx];
    snprintf(f->name, sizeof(f->name), "%s", p->cur.text);
    sl_ast_next_tok(p);

    if (!sl_ast_expect(p, SL_T_COLON)) return false;
    if (p->cur.kind != SL_T_IDENT) {
      p->error = true;
      return false;
    }
    snprintf(f->ts_type, sizeof(f->ts_type), "%s", p->cur.text);
    sl_ast_next_tok(p);
    f->offset = idx * 8u;

    if (p->cur.kind == SL_T_SEMI || p->cur.kind == SL_T_COMMA) {
      sl_ast_next_tok(p);
    } else if (p->cur.kind != SL_T_RBRACE) {
      if (!sl_ast_expect(p, SL_T_SEMI)) return false;
    }
  }
  if (!sl_ast_expect(p, SL_T_RBRACE)) return false;
  st->byte_size = st->field_count * 8u;
  return !p->error;
}

static bool sl_ast_parse_func_decl(sl_ast_parser_t *p, bool exported) {
  if (!sl_ast_expect(p, SL_T_KW_FUNCTION)) return false;
  if (p->prog->func_count >= SL_AST_MAX_FUNCS || p->cur.kind != SL_T_IDENT) {
    p->error = true;
    return false;
  }
  sl_ast_func_t *fn = &p->prog->funcs[p->prog->func_count++];
  memset(fn, 0, sizeof(*fn));
  fn->exported = exported;
  fn->body_stmt = -1;
  snprintf(fn->name, sizeof(fn->name), "%s", p->cur.text);
  sl_ast_next_tok(p);

  if (!sl_ast_expect(p, SL_T_LPAREN)) return false;
  while (p->cur.kind != SL_T_RPAREN && p->cur.kind != SL_T_EOF && !p->error) {
    if (fn->param_count >= SL_AST_MAX_PARAMS || p->cur.kind != SL_T_IDENT) {
      p->error = true;
      return false;
    }
    sl_ast_param_t *param = &fn->params[fn->param_count++];
    snprintf(param->name, sizeof(param->name), "%s", p->cur.text);
    sl_ast_next_tok(p);

    if (p->cur.kind == SL_T_COLON) {
      sl_ast_next_tok(p);
      if (p->cur.kind != SL_T_IDENT) {
        p->error = true;
        return false;
      }
      snprintf(param->ts_type, sizeof(param->ts_type), "%s", p->cur.text);
      sl_ast_next_tok(p);
    } else {
      snprintf(param->ts_type, sizeof(param->ts_type), "i64");
    }

    if (p->cur.kind == SL_T_COMMA) {
      sl_ast_next_tok(p);
    } else {
      break;
    }
  }
  if (!sl_ast_expect(p, SL_T_RPAREN)) return false;

  if (p->cur.kind == SL_T_COLON) {
    sl_ast_next_tok(p);
    if (p->cur.kind != SL_T_IDENT) {
      p->error = true;
      return false;
    }
    snprintf(fn->ret_type, sizeof(fn->ret_type), "%s", p->cur.text);
    sl_ast_next_tok(p);
  } else {
    snprintf(fn->ret_type, sizeof(fn->ret_type), "i64");
  }

  fn->body_stmt = sl_ast_parse_block(p);
  return fn->body_stmt >= 0 && !p->error;
}

static void sl_resolve_rel_path(const char *base_file, const char *rel,
                                char *out, size_t cap) {
  char dir[512];
  snprintf(dir, sizeof(dir), "%s", base_file);
  char *s1 = strrchr(dir, '/');
  char *s2 = strrchr(dir, '\\');
  char *sep = (s1 > s2) ? s1 : s2;
  if (sep) *sep = '\0';
  else snprintf(dir, sizeof(dir), ".");
  snprintf(out, cap, "%s/%s", dir, rel);
}

static void sl_mark_expr(const sl_ast_prog_t *prog, int idx,
                         bool *live_consts, bool *live_funcs, bool *changed) {
  if (idx < 0 || idx >= prog->expr_count) return;
  const sl_expr_t *e = &prog->exprs[idx];
  if (e->kind == SL_E_VAR) {
    for (uint32_t i = 0; i < prog->const_count; ++i) {
      if (!live_consts[i] && strcmp(prog->consts[i].name, e->name) == 0) {
        live_consts[i] = true;
        *changed = true;
      }
    }
  } else if (e->kind == SL_E_BIN) {
    sl_mark_expr(prog, e->left, live_consts, live_funcs, changed);
    sl_mark_expr(prog, e->right, live_consts, live_funcs, changed);
  } else if (e->kind == SL_E_CALL) {
    for (uint32_t i = 0; i < prog->func_count; ++i) {
      if (!live_funcs[i] && strcmp(prog->funcs[i].name, e->name) == 0) {
        live_funcs[i] = true;
        *changed = true;
      }
    }
    for (int a = 0; a < e->arg_count; ++a) {
      sl_mark_expr(prog, e->args[a], live_consts, live_funcs, changed);
    }
  }
}

static void sl_mark_stmt(const sl_ast_prog_t *prog, int idx,
                         bool *live_consts, bool *live_funcs, bool *changed) {
  if (idx < 0 || idx >= prog->stmt_count) return;
  const sl_stmt_t *s = &prog->stmts[idx];
  switch (s->kind) {
    case SL_S_BLOCK:
      for (int i = 0; i < s->count; ++i)
        sl_mark_stmt(prog, s->stmts[i], live_consts, live_funcs, changed);
      return;
    case SL_S_LET:
      sl_mark_expr(prog, s->init_expr, live_consts, live_funcs, changed);
      return;
    case SL_S_ASSIGN:
    case SL_S_FIELD_ASSIGN:
      sl_mark_expr(prog, s->val_expr, live_consts, live_funcs, changed);
      return;
    case SL_S_IF:
      sl_mark_expr(prog, s->cond_expr, live_consts, live_funcs, changed);
      sl_mark_stmt(prog, s->then_stmt, live_consts, live_funcs, changed);
      sl_mark_stmt(prog, s->else_stmt, live_consts, live_funcs, changed);
      return;
    case SL_S_WHILE:
      sl_mark_expr(prog, s->cond_expr, live_consts, live_funcs, changed);
      sl_mark_stmt(prog, s->body_stmt, live_consts, live_funcs, changed);
      return;
    case SL_S_FOR:
      sl_mark_stmt(prog, s->init_stmt, live_consts, live_funcs, changed);
      sl_mark_expr(prog, s->cond_expr, live_consts, live_funcs, changed);
      sl_mark_stmt(prog, s->step_stmt, live_consts, live_funcs, changed);
      sl_mark_stmt(prog, s->body_stmt, live_consts, live_funcs, changed);
      return;
    case SL_S_RETURN:
    case SL_S_EXPR:
      sl_mark_expr(prog, s->val_expr, live_consts, live_funcs, changed);
      return;
  }
}

/* Rollup-style AST tree-shaker: keeps only entry exports & reachable symbols. */
static void sl_treeshake_prog(sl_ast_prog_t *prog) {
  bool live_consts[SL_AST_MAX_CONSTS];
  bool live_funcs[SL_AST_MAX_FUNCS];
  memset(live_consts, 0, sizeof(live_consts));
  memset(live_funcs, 0, sizeof(live_funcs));

  for (uint32_t i = 0; i < prog->const_count; ++i) {
    if (prog->consts[i].exported) live_consts[i] = true;
  }
  for (uint32_t i = 0; i < prog->func_count; ++i) {
    if (prog->funcs[i].exported) live_funcs[i] = true;
  }

  bool changed = true;
  while (changed) {
    changed = false;
    for (uint32_t i = 0; i < prog->func_count; ++i) {
      if (live_funcs[i]) {
        sl_mark_stmt(prog, prog->funcs[i].body_stmt, live_consts, live_funcs, &changed);
      }
    }
  }

  uint32_t nc = 0;
  for (uint32_t i = 0; i < prog->const_count; ++i) {
    if (live_consts[i]) prog->consts[nc++] = prog->consts[i];
  }
  prog->const_count = nc;

  uint32_t nf = 0;
  for (uint32_t i = 0; i < prog->func_count; ++i) {
    if (live_funcs[i]) prog->funcs[nf++] = prog->funcs[i];
  }
  prog->func_count = nf;
}

static bool sl_parse_mts_unit(const char *path, sl_ast_prog_t *out,
                              bool is_entry, char visited[][512],
                              uint32_t *visited_count) {
  for (uint32_t i = 0; i < *visited_count; ++i) {
    if (strcmp(visited[i], path) == 0) return true; /* once-only dedup */
  }
  if (*visited_count < 32u) {
    snprintf(visited[(*visited_count)++], 512u, "%s", path);
  }

  char *src = host_read_text_file(path);
  if (src == NULL) return false;

  sl_ast_parser_t p;
  memset(&p, 0, sizeof(p));
  p.src = src;
  p.prog = out;
  sl_ast_next_tok(&p);

  while (p.cur.kind != SL_T_EOF && !p.error) {
    if (p.cur.kind == SL_T_KW_IMPORT) {
      /* Scan raw source line for `import ... from '...'` (skip `import type`) */
      const char *imp_start = p.src + p.pos;
      bool is_type_only = (strncmp(imp_start, "type", 4) == 0 &&
                           isspace((unsigned char)imp_start[4]));
      const char *semi = strchr(imp_start, ';');
      if (!is_type_only && semi != NULL) {
        const char *q1 = NULL;
        for (const char *scan = imp_start; scan < semi; ++scan) {
          if (*scan == '\'' || *scan == '"') { q1 = scan; break; }
        }
        if (q1 != NULL) {
          char quote = *q1++;
          const char *q2 = strchr(q1, quote);
          if (q2 != NULL && q2 < semi) {
            char rel[256];
            size_t rlen = (size_t)(q2 - q1);
            if (rlen >= sizeof(rel)) rlen = sizeof(rel) - 1u;
            memcpy(rel, q1, rlen);
            rel[rlen] = '\0';
            if (host_has_suffix(rel, ".mts") && !host_has_suffix(rel, "types.mts")) {
              char resolved[512];
              sl_resolve_rel_path(path, rel, resolved, sizeof(resolved));
              if (!sl_parse_mts_unit(resolved, out, false, visited, visited_count)) {
                free(src);
                return false;
              }
            }
          }
        }
      }
      while (p.cur.kind != SL_T_SEMI && p.cur.kind != SL_T_EOF) {
        sl_ast_next_tok(&p);
      }
      if (p.cur.kind == SL_T_SEMI) sl_ast_next_tok(&p);
      continue;
    }

    bool exported = false;
    if (p.cur.kind == SL_T_KW_EXPORT) {
      exported = is_entry;
      sl_ast_next_tok(&p);
    }

    if (p.cur.kind == SL_T_KW_CONST) {
      uint32_t before = out->const_count;
      if (!sl_ast_parse_const_decl(&p)) break;
      if (out->const_count > before) out->consts[before].exported = exported;
    } else if (p.cur.kind == SL_T_KW_INTERFACE) {
      if (!sl_ast_parse_interface_decl(&p)) break;
    } else if (p.cur.kind == SL_T_KW_FUNCTION) {
      if (!sl_ast_parse_func_decl(&p, exported)) break;
    } else {
      p.error = true;
      break;
    }
  }

  bool ok = !p.error;
  free(src);
  return ok;
}

/* Compile-time AST constant folder: pre-computes constant shifts, masks,
 * arithmetic, and top-level `const` references before codegen. */
static bool sl_is_param_name(const sl_ast_func_t *fn, const char *name) {
  if (!fn) return false;
  for (uint32_t i = 0; i < fn->param_count; ++i) {
    if (strcmp(fn->params[i].name, name) == 0) return true;
  }
  return false;
}

static void sl_fold_expr(sl_ast_prog_t *prog, const sl_ast_func_t *fn, int idx) {
  if (idx < 0 || idx >= prog->expr_count) return;
  sl_expr_t *e = &prog->exprs[idx];
  if (e->kind == SL_E_VAR) {
    if (!sl_is_param_name(fn, e->name)) {
      for (uint32_t i = 0; i < prog->const_count; ++i) {
        if (strcmp(prog->consts[i].name, e->name) == 0) {
          e->kind = SL_E_NUM;
          e->num = prog->consts[i].val;
          return;
        }
      }
    }
    return;
  }
  if (e->kind == SL_E_CALL) {
    for (int a = 0; a < e->arg_count; ++a) sl_fold_expr(prog, fn, e->args[a]);
    return;
  }
  if (e->kind != SL_E_BIN) return;

  sl_fold_expr(prog, fn, e->left);
  sl_fold_expr(prog, fn, e->right);
  if (e->left < 0 || e->right < 0) return;
  const sl_expr_t *le = &prog->exprs[e->left];
  const sl_expr_t *re = &prog->exprs[e->right];
  if (le->kind != SL_E_NUM || re->kind != SL_E_NUM) return;

  uint64_t l = (uint64_t)le->num;
  uint64_t r = (uint64_t)re->num;
  int64_t res = 0;
  switch (e->op) {
    case SL_OP_ADD:  res = (int64_t)(l + r); break;
    case SL_OP_SUB:  res = (int64_t)(l - r); break;
    case SL_OP_MUL:  res = (int64_t)(l * r); break;
    case SL_OP_BAND: res = (int64_t)(l & r); break;
    case SL_OP_BOR:  res = (int64_t)(l | r); break;
    case SL_OP_BXOR: res = (int64_t)(l ^ r); break;
    case SL_OP_SHL:  res = (int64_t)(l << (r & 63u)); break;
    case SL_OP_SHR:  res = (int64_t)(l >> (r & 63u)); break;
    case SL_OP_EQ:   res = (l == r) ? 1 : 0; break;
    case SL_OP_NE:   res = (l != r) ? 1 : 0; break;
    case SL_OP_LT:   res = (l < r) ? 1 : 0; break;
    case SL_OP_LE:   res = (l <= r) ? 1 : 0; break;
    case SL_OP_GT:   res = (l > r) ? 1 : 0; break;
    case SL_OP_GE:   res = (l >= r) ? 1 : 0; break;
    case SL_OP_LAND: res = (l != 0u && r != 0u) ? 1 : 0; break;
    case SL_OP_LOR:  res = (l != 0u || r != 0u) ? 1 : 0; break;
  }
  e->kind = SL_E_NUM;
  e->num = res;
  e->left = -1;
  e->right = -1;
}

static void sl_fold_stmt(sl_ast_prog_t *prog, const sl_ast_func_t *fn, int idx) {
  if (idx < 0 || idx >= prog->stmt_count) return;
  sl_stmt_t *s = &prog->stmts[idx];
  switch (s->kind) {
    case SL_S_BLOCK:
      for (int i = 0; i < s->count; ++i) sl_fold_stmt(prog, fn, s->stmts[i]);
      return;
    case SL_S_LET:
      sl_fold_expr(prog, fn, s->init_expr);
      return;
    case SL_S_ASSIGN:
    case SL_S_FIELD_ASSIGN:
      sl_fold_expr(prog, fn, s->val_expr);
      return;
    case SL_S_IF:
      sl_fold_expr(prog, fn, s->cond_expr);
      sl_fold_stmt(prog, fn, s->then_stmt);
      sl_fold_stmt(prog, fn, s->else_stmt);
      return;
    case SL_S_WHILE:
      sl_fold_expr(prog, fn, s->cond_expr);
      sl_fold_stmt(prog, fn, s->body_stmt);
      return;
    case SL_S_FOR:
      sl_fold_stmt(prog, fn, s->init_stmt);
      sl_fold_expr(prog, fn, s->cond_expr);
      sl_fold_stmt(prog, fn, s->step_stmt);
      sl_fold_stmt(prog, fn, s->body_stmt);
      return;
    case SL_S_RETURN:
    case SL_S_EXPR:
      sl_fold_expr(prog, fn, s->val_expr);
      return;
  }
}

static void sl_fold_prog(sl_ast_prog_t *prog) {
  for (uint32_t i = 0; i < prog->func_count; ++i) {
    sl_fold_stmt(prog, &prog->funcs[i], prog->funcs[i].body_stmt);
  }
}

static inline bool sl_parse_mts_source(const char *src, sl_ast_prog_t *out) {
  if (src == NULL || out == NULL) return false;
  memset(out, 0, sizeof(*out));

  sl_ast_parser_t p;
  memset(&p, 0, sizeof(p));
  p.src = src;
  p.prog = out;
  sl_ast_next_tok(&p);

  while (p.cur.kind != SL_T_EOF && !p.error) {
    if (p.cur.kind == SL_T_KW_IMPORT) {
      while (p.cur.kind != SL_T_SEMI && p.cur.kind != SL_T_EOF) {
        sl_ast_next_tok(&p);
      }
      if (p.cur.kind == SL_T_SEMI) sl_ast_next_tok(&p);
      continue;
    }

    bool exported = false;
    if (p.cur.kind == SL_T_KW_EXPORT) {
      exported = true;
      sl_ast_next_tok(&p);
    }

    if (p.cur.kind == SL_T_KW_CONST) {
      uint32_t before = out->const_count;
      if (!sl_ast_parse_const_decl(&p)) break;
      if (out->const_count > before) out->consts[before].exported = exported;
    } else if (p.cur.kind == SL_T_KW_INTERFACE) {
      if (!sl_ast_parse_interface_decl(&p)) break;
    } else if (p.cur.kind == SL_T_KW_FUNCTION) {
      if (!sl_ast_parse_func_decl(&p, exported)) break;
    } else {
      p.error = true;
      break;
    }
  }

  if (!p.error) {
    sl_fold_prog(out);
    sl_treeshake_prog(out);
  }
  return !p.error;
}

static bool sl_parse_mts_file(const char *path, sl_ast_prog_t *out) {
  if (path == NULL || out == NULL) return false;
  memset(out, 0, sizeof(*out));
  char visited[32][512];
  uint32_t visited_count = 0;
  if (!sl_parse_mts_unit(path, out, true, visited, &visited_count)) return false;
  sl_fold_prog(out);
  sl_treeshake_prog(out);
  return true;
}

