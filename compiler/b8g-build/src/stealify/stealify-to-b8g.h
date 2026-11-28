/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/stealify-to-b8g.h - Real AST -> `b8g-b8g` Native ISA Compiler.
 *
 * ZERO C intermediate, ZERO LLVM, ZERO OS DLL format:
 * consumes the recursive-descent AST from `stealify-ast.h` and lowers full
 * StealifyLang programs (constants, locals, expressions, `if`/`else`, `while`,
 * `for` loops, internal & exported `CALL`/`RET`, and 1-cycle hardware
 * `B8G_OP_GATE`) directly into 32-bit `b8g-b8g` machine instructions.
 */
#pragma once

#include "b8g-isa.h"
#include "stealify-ast.h"

enum {
  B8G_BIN_MAGIC = 0x49473842, /* 'B8GI' */
  B8G_BIN_MAX_EXPORTS = 64,
  B8G_BIN_MAX_INSNS = 2048,
  B8G_CALL_SPILL_BASE = 3072u /* Top 1 KB of 4 KB c[0] arena for call-frame spills */
};

typedef struct {
  char name[32];
  uint32_t pc;
  uint32_t insn_len;
} b8g_bin_export_t;

typedef struct {
  const sl_ast_prog_t *prog;
  uint32_t code[B8G_BIN_MAX_INSNS];
  uint32_t count;
  /* Per-function variable -> register map (r1..r9) */
  char var_names[10][64];
  uint32_t var_regs[10];
  uint32_t var_count;
  uint32_t next_local_reg;
  /* Deferred CALL patch table */
  uint32_t patch_pc[128];
  char patch_target[128][64];
  uint32_t patch_count;
  bool error;
} b8g_cg_t;

static uint32_t cg_emit(b8g_cg_t *cg, uint32_t insn) {
  if (cg->count >= B8G_BIN_MAX_INSNS) {
    cg->error = true;
    return 0u;
  }
  uint32_t pc = cg->count++;
  cg->code[pc] = insn;
  return pc;
}

static bool cg_lookup_var(const b8g_cg_t *cg, const char *name, uint32_t *out_reg) {
  for (uint32_t i = 0; i < cg->var_count; ++i) {
    if (strcmp(cg->var_names[i], name) == 0) {
      *out_reg = cg->var_regs[i];
      return true;
    }
  }
  return false;
}

static bool cg_lookup_const(const b8g_cg_t *cg, const char *name, int64_t *out_val) {
  for (uint32_t i = 0; i < cg->prog->const_count; ++i) {
    if (strcmp(cg->prog->consts[i].name, name) == 0) {
      *out_val = cg->prog->consts[i].val;
      return true;
    }
  }
  return false;
}

static uint32_t cg_alloc_local(b8g_cg_t *cg, const char *name) {
  uint32_t existing = 0;
  if (cg_lookup_var(cg, name, &existing)) return existing;
  if (cg->var_count >= 10u || cg->next_local_reg > 9u) {
    cg->error = true;
    return 9u;
  }
  uint32_t r = cg->next_local_reg++;
  snprintf(cg->var_names[cg->var_count], 64u, "%s", name);
  cg->var_regs[cg->var_count] = r;
  cg->var_count++;
  return r;
}

static bool cg_lookup_field_offset(const b8g_cg_t *cg, const char *field_name,
                                   uint32_t *out_offset) {
  for (uint32_t i = 0; i < cg->prog->struct_count; ++i) {
    const sl_ast_struct_t *st = &cg->prog->structs[i];
    for (uint32_t j = 0; j < st->field_count; ++j) {
      if (strcmp(st->fields[j].name, field_name) == 0) {
        *out_offset = st->fields[j].offset;
        return true;
      }
    }
  }
  return false;
}

/* Emit any 64-bit compile-time constant into `dst` (1 insn when <= 14 bits). */
static void cg_emit_u64(b8g_cg_t *cg, uint32_t dst, uint64_t val) {
  if (val <= 0x3FFFu) {
    cg_emit(cg, b8g_insn(B8G_OP_MOVI, dst, 0u, 0u, (uint32_t)val));
    return;
  }
  int top = 0;
  for (int s = 56; s >= 0; s -= 14) {
    if (((val >> s) & 0x3FFFu) != 0u) { top = s; break; }
  }
  cg_emit(cg, b8g_insn(B8G_OP_MOVI, dst, 0u, 0u, (uint32_t)((val >> top) & 0x3FFFu)));
  for (int s = top - 14; s >= 0; s -= 14) {
    uint32_t chunk = (uint32_t)((val >> s) & 0x3FFFu);
    cg_emit(cg, b8g_insn(B8G_OP_MOVI, 15u, 0u, 0u, 14u));
    cg_emit(cg, b8g_insn(B8G_OP_SHL, dst, dst, 15u, 0u));
    if (chunk != 0u) {
      cg_emit(cg, b8g_insn(B8G_OP_MOVI, 15u, 0u, 0u, chunk));
      cg_emit(cg, b8g_insn(B8G_OP_OR, dst, dst, 15u, 0u));
    }
  }
}

/* Emit expression into `dst`, using scratch regs starting at `tmp`. */
static void cg_emit_expr(b8g_cg_t *cg, int expr_idx, uint32_t dst, uint32_t tmp) {
  if (expr_idx < 0 || expr_idx >= cg->prog->expr_count || cg->error) {
    cg->error = true;
    return;
  }
  const sl_expr_t *e = &cg->prog->exprs[expr_idx];

  if (e->kind == SL_E_NUM) {
    cg_emit_u64(cg, dst, (uint64_t)e->num);
    return;
  }

  if (e->kind == SL_E_FIELD) {
    uint32_t off = 0;
    if (!cg_lookup_field_offset(cg, e->field, &off)) {
      fprintf(stderr, "stealify-to-b8g: unknown struct field '%s.%s'\n", e->name, e->field);
      cg->error = true;
      return;
    }
    /* Hardware bounds- & tag-checked 64-bit load from capability c[0] + off */
    cg_emit(cg, b8g_insn(B8G_OP_MOVI, 15u, 0u, 0u, 0u));
    cg_emit(cg, b8g_insn(B8G_OP_CLD, dst, 0u, 15u, off));
    return;
  }

  if (e->kind == SL_E_VAR) {
    uint32_t r = 0;
    int64_t cval = 0;
    if (cg_lookup_var(cg, e->name, &r)) {
      if (r != dst) cg_emit(cg, b8g_insn(B8G_OP_MOV, dst, r, 0u, 0u));
      return;
    }
    if (cg_lookup_const(cg, e->name, &cval)) {
      cg_emit_u64(cg, dst, (uint64_t)cval);
      return;
    }
    fprintf(stderr, "stealify-to-b8g: unknown identifier '%s'\n", e->name);
    cg->error = true;
    return;
  }

  if (e->kind == SL_E_CALL) {
    /* Torque-style raw b8g-b8g hardware ISA intrinsics (1-cycle direct emit) */
    if (strcmp(e->name, "b8gGate") == 0 && e->arg_count == 2) {
      uint32_t ra = (tmp == dst) ? (tmp + 1u) : tmp;
      uint32_t rb = ra + 1u;
      cg_emit_expr(cg, e->args[0], ra, ra);
      cg_emit_expr(cg, e->args[1], rb, rb);
      cg_emit(cg, b8g_insn(B8G_OP_GATE, dst, ra, rb, 0u));
      return;
    }
    if (strcmp(e->name, "b8gPrint") == 0 && e->arg_count == 1 &&
        cg->prog->exprs[e->args[0]].kind == SL_E_STR) {
      const sl_expr_t *se = &cg->prog->exprs[e->args[0]];
      uint32_t len = se->str_len;
      uint32_t val_reg = (tmp == dst) ? (tmp + 1u) : tmp;
      if (val_reg >= 14u) val_reg = 13u;
      /* Store byte length at c[0] + 0 */
      cg_emit_u64(cg, val_reg, (uint64_t)len);
      cg_emit(cg, b8g_insn(B8G_OP_MOVI, 15u, 0u, 0u, 0u));
      cg_emit(cg, b8g_insn(B8G_OP_CST, val_reg, 0u, 15u, 0u));
      /* Pack string bytes in 8-byte little-endian u64 chunks starting at c[0] + 8 */
      for (uint32_t off = 0u; off < len; off += 8u) {
        uint64_t chunk = 0u;
        for (uint32_t b = 0u; b < 8u && (off + b) < len; ++b) {
          chunk |= ((uint64_t)(uint8_t)se->str_val[off + b]) << (b * 8u);
        }
        cg_emit_u64(cg, val_reg, chunk);
        cg_emit(cg, b8g_insn(B8G_OP_MOVI, 15u, 0u, 0u, 0u));
        cg_emit(cg, b8g_insn(B8G_OP_CST, val_reg, 0u, 15u, 8u + off));
      }
      /* Kick 1 Mode-B ring op (B8G_SI_OP_STREAM_PUSH) */
      cg_emit(cg, b8g_insn(B8G_OP_KICK, dst, 0u, 0u, 1u));
      return;
    }
    if (strcmp(e->name, "b8gKick") == 0 && e->arg_count == 1 &&
        cg->prog->exprs[e->args[0]].kind == SL_E_NUM) {
      uint32_t imm = (uint32_t)(cg->prog->exprs[e->args[0]].num & 0x3FFFu);
      cg_emit(cg, b8g_insn(B8G_OP_KICK, dst, 0u, 0u, imm));
      return;
    }
    if (strcmp(e->name, "b8gLoad") == 0 && e->arg_count == 2 &&
        cg->prog->exprs[e->args[0]].kind == SL_E_NUM) {
      uint32_t cap_reg = (uint32_t)(cg->prog->exprs[e->args[0]].num & 0x7u);
      uint32_t off_reg = (tmp == dst) ? (tmp + 1u) : tmp;
      cg_emit_expr(cg, e->args[1], off_reg, off_reg);
      cg_emit(cg, b8g_insn(B8G_OP_CLD, dst, cap_reg, off_reg, 0u));
      return;
    }
    if (strcmp(e->name, "b8gStore") == 0 && e->arg_count == 3 &&
        cg->prog->exprs[e->args[0]].kind == SL_E_NUM) {
      uint32_t cap_reg = (uint32_t)(cg->prog->exprs[e->args[0]].num & 0x7u);
      uint32_t off_reg = (tmp == dst) ? (tmp + 1u) : tmp;
      uint32_t val_reg = off_reg + 1u;
      cg_emit_expr(cg, e->args[1], off_reg, off_reg);
      cg_emit_expr(cg, e->args[2], val_reg, val_reg);
      cg_emit(cg, b8g_insn(B8G_OP_CST, val_reg, cap_reg, off_reg, 0u));
      if (val_reg != dst) cg_emit(cg, b8g_insn(B8G_OP_MOV, dst, val_reg, 0u, 0u));
      return;
    }
    if (strcmp(e->name, "b8gWipe") == 0 && e->arg_count == 1 &&
        cg->prog->exprs[e->args[0]].kind == SL_E_NUM) {
      uint32_t cap_reg = (uint32_t)(cg->prog->exprs[e->args[0]].num & 0x7u);
      cg_emit(cg, b8g_insn(B8G_OP_CWIPE, 0u, cap_reg, 0u, 0u));
      cg_emit(cg, b8g_insn(B8G_OP_MOVI, dst, 0u, 0u, 0u));
      return;
    }
    if (strcmp(e->name, "b8gAsm") == 0 && e->arg_count == 5) {
      uint32_t op  = (uint32_t)cg->prog->exprs[e->args[0]].num;
      uint32_t rd  = (uint32_t)cg->prog->exprs[e->args[1]].num;
      uint32_t ra  = (uint32_t)cg->prog->exprs[e->args[2]].num;
      uint32_t rb  = (uint32_t)cg->prog->exprs[e->args[3]].num;
      uint32_t imm = (uint32_t)cg->prog->exprs[e->args[4]].num;
      cg_emit(cg, b8g_insn(op, rd, ra, rb, imm));
      if (rd != dst) cg_emit(cg, b8g_insn(B8G_OP_MOV, dst, rd, 0u, 0u));
      return;
    }

    /* Intra-module cross-function call via B8G_OP_CALL + 2-pass PC fixup:
     * 1. Save live caller regs (params/locals r1..r(next_local_reg-1) and
     *    in-flight expression temps r10..r(tmp-1)) into c[0] at B8G_CALL_SPILL_BASE + r14.
     * 2. Evaluate each argument into `tmp` and push onto the c[0] spill frame so
     *    nested calls (e.g. `add(doubleIt(10), doubleIt(11))`) never clobber prior args.
     * 3. Pop evaluated arguments into r1..rN, emit B8G_OP_CALL (patched in pass 2),
     *    restore caller regs & r14, and move return value r0 -> dst. */
    int argc = e->arg_count;
    if (argc > 6 || tmp >= 14u) {
      fprintf(stderr, "stealify-to-b8g: call '%s' exceeds register/arg limit (argc=%d, tmp=%u)\n",
              e->name, argc, (unsigned)tmp);
      cg->error = true;
      return;
    }

    uint32_t save_regs[14];
    uint32_t save_count = 0u;
    for (uint32_t r = 1u; r < cg->next_local_reg && r <= 9u; ++r) {
      save_regs[save_count++] = r;
    }
    for (uint32_t r = 10u; r < tmp && r < 14u; ++r) {
      save_regs[save_count++] = r;
    }

    if (save_count > 0u) {
      for (uint32_t k = 0u; k < save_count; ++k) {
        cg_emit(cg, b8g_insn(B8G_OP_CST, save_regs[k], 0u, 14u,
                             B8G_CALL_SPILL_BASE + k * 8u));
      }
      cg_emit(cg, b8g_insn(B8G_OP_MOVI, 15u, 0u, 0u, save_count * 8u));
      cg_emit(cg, b8g_insn(B8G_OP_ADD, 14u, 14u, 15u, 0u));
    }

    for (int i = 0; i < argc; ++i) {
      cg_emit_expr(cg, e->args[i], tmp, tmp);
      cg_emit(cg, b8g_insn(B8G_OP_CST, tmp, 0u, 14u, B8G_CALL_SPILL_BASE));
      cg_emit(cg, b8g_insn(B8G_OP_MOVI, 15u, 0u, 0u, 8u));
      cg_emit(cg, b8g_insn(B8G_OP_ADD, 14u, 14u, 15u, 0u));
    }

    if (argc > 0) {
      cg_emit(cg, b8g_insn(B8G_OP_MOVI, 15u, 0u, 0u, (uint32_t)argc * 8u));
      cg_emit(cg, b8g_insn(B8G_OP_SUB, 14u, 14u, 15u, 0u));
      for (int i = 0; i < argc; ++i) {
        cg_emit(cg, b8g_insn(B8G_OP_CLD, (uint32_t)(i + 1), 0u, 14u,
                             B8G_CALL_SPILL_BASE + (uint32_t)i * 8u));
      }
    }

    if (cg->patch_count < 128u) {
      cg->patch_pc[cg->patch_count] = cg_emit(cg, b8g_insn(B8G_OP_CALL, 0u, 0u, 0u, 0u));
      snprintf(cg->patch_target[cg->patch_count], 64u, "%s", e->name);
      cg->patch_count++;
    } else {
      cg->error = true;
    }

    if (save_count > 0u) {
      cg_emit(cg, b8g_insn(B8G_OP_MOVI, 15u, 0u, 0u, save_count * 8u));
      cg_emit(cg, b8g_insn(B8G_OP_SUB, 14u, 14u, 15u, 0u));
      for (uint32_t k = 0u; k < save_count; ++k) {
        cg_emit(cg, b8g_insn(B8G_OP_CLD, save_regs[k], 0u, 14u,
                             B8G_CALL_SPILL_BASE + k * 8u));
      }
    }

    if (dst != 0u) cg_emit(cg, b8g_insn(B8G_OP_MOV, dst, 0u, 0u, 0u));
    return;
  }

  if (e->kind == SL_E_BIN) {
    /* Hardware 1-cycle B8G_OP_GATE peephole: (((a & b) ^ b) === 0) */
    if ((e->op == SL_OP_EQ || e->op == SL_OP_NE) &&
        cg->prog->exprs[e->right].kind == SL_E_NUM &&
        cg->prog->exprs[e->right].num == 0 &&
        cg->prog->exprs[e->left].kind == SL_E_BIN &&
        cg->prog->exprs[e->left].op == SL_OP_BXOR) {
      const sl_expr_t *x = &cg->prog->exprs[e->left];
      if (cg->prog->exprs[x->left].kind == SL_E_BIN &&
          cg->prog->exprs[x->left].op == SL_OP_BAND) {
        const sl_expr_t *a = &cg->prog->exprs[x->left];
        uint32_t ra = tmp;
        uint32_t rb = tmp + 1u;
        cg_emit_expr(cg, a->left, ra, tmp);
        cg_emit_expr(cg, a->right, rb, tmp + 1u);
        cg_emit(cg, b8g_insn(B8G_OP_GATE, dst, ra, rb, 0u));
        if (e->op == SL_OP_NE) {
          /* Invert 0/1 -> 1/0: dst = dst ^ 1 */
          cg_emit(cg, b8g_insn(B8G_OP_MOVI, 15u, 0u, 0u, 1u));
          cg_emit(cg, b8g_insn(B8G_OP_XOR, dst, dst, 15u, 0u));
        }
        return;
      }
    }

    /* Short-circuit logical && and || */
    if (e->op == SL_OP_LAND) {
      cg_emit_expr(cg, e->left, dst, tmp);
      cg_emit(cg, b8g_insn(B8G_OP_MOVI, 15u, 0u, 0u, 0u));
      uint32_t skip_pc = cg_emit(cg, b8g_insn(B8G_OP_BEQ, 0u, dst, 15u, 0u));
      cg_emit_expr(cg, e->right, dst, tmp);
      cg->code[skip_pc] = b8g_insn(B8G_OP_BEQ, 0u, dst, 15u, cg->count);
      return;
    }
    if (e->op == SL_OP_LOR) {
      cg_emit_expr(cg, e->left, dst, tmp);
      cg_emit(cg, b8g_insn(B8G_OP_MOVI, 15u, 0u, 0u, 0u));
      uint32_t skip_pc = cg_emit(cg, b8g_insn(B8G_OP_BNE, 0u, dst, 15u, 0u));
      cg_emit_expr(cg, e->right, dst, tmp);
      cg->code[skip_pc] = b8g_insn(B8G_OP_BNE, 0u, dst, 15u, cg->count);
      return;
    }

    /* Pure ALU ops can reuse `tmp` directly (left-associative chains stay in 3 regs).
       Comparisons keep `rl` disjoint from `dst` so MOVI dst never clobbers `rl`. */
    bool is_cmp = (e->op == SL_OP_EQ || e->op == SL_OP_NE || e->op == SL_OP_LT ||
                   e->op == SL_OP_LE || e->op == SL_OP_GT || e->op == SL_OP_GE);
    uint32_t rl = (is_cmp && tmp == dst) ? (tmp + 1u) : tmp;
    uint32_t rr = rl + 1u;
    cg_emit_expr(cg, e->left, rl, rl);
    cg_emit_expr(cg, e->right, rr, rr);

    switch (e->op) {
      case SL_OP_ADD:  cg_emit(cg, b8g_insn(B8G_OP_ADD, dst, rl, rr, 0u)); return;
      case SL_OP_SUB:  cg_emit(cg, b8g_insn(B8G_OP_SUB, dst, rl, rr, 0u)); return;
      case SL_OP_MUL:  cg_emit(cg, b8g_insn(B8G_OP_MUL, dst, rl, rr, 0u)); return;
      case SL_OP_BAND: cg_emit(cg, b8g_insn(B8G_OP_AND, dst, rl, rr, 0u)); return;
      case SL_OP_BOR:  cg_emit(cg, b8g_insn(B8G_OP_OR,  dst, rl, rr, 0u)); return;
      case SL_OP_BXOR: cg_emit(cg, b8g_insn(B8G_OP_XOR, dst, rl, rr, 0u)); return;
      case SL_OP_SHL:  cg_emit(cg, b8g_insn(B8G_OP_SHL, dst, rl, rr, 0u)); return;
      case SL_OP_SHR:  cg_emit(cg, b8g_insn(B8G_OP_SHR, dst, rl, rr, 0u)); return;
      case SL_OP_EQ:
        cg_emit(cg, b8g_insn(B8G_OP_MOVI, dst, 0u, 0u, 1u));
        cg_emit(cg, b8g_insn(B8G_OP_BEQ, 0u, rl, rr, cg->count + 2u));
        cg_emit(cg, b8g_insn(B8G_OP_MOVI, dst, 0u, 0u, 0u));
        return;
      case SL_OP_NE:
        cg_emit(cg, b8g_insn(B8G_OP_MOVI, dst, 0u, 0u, 1u));
        cg_emit(cg, b8g_insn(B8G_OP_BNE, 0u, rl, rr, cg->count + 2u));
        cg_emit(cg, b8g_insn(B8G_OP_MOVI, dst, 0u, 0u, 0u));
        return;
      case SL_OP_LT:
        cg_emit(cg, b8g_insn(B8G_OP_MOVI, dst, 0u, 0u, 1u));
        cg_emit(cg, b8g_insn(B8G_OP_BLT, 0u, rl, rr, cg->count + 2u));
        cg_emit(cg, b8g_insn(B8G_OP_MOVI, dst, 0u, 0u, 0u));
        return;
      case SL_OP_GT:
        cg_emit(cg, b8g_insn(B8G_OP_MOVI, dst, 0u, 0u, 1u));
        cg_emit(cg, b8g_insn(B8G_OP_BLT, 0u, rr, rl, cg->count + 2u));
        cg_emit(cg, b8g_insn(B8G_OP_MOVI, dst, 0u, 0u, 0u));
        return;
      case SL_OP_LE: /* !(rr < rl) */
        cg_emit(cg, b8g_insn(B8G_OP_MOVI, dst, 0u, 0u, 0u));
        cg_emit(cg, b8g_insn(B8G_OP_BLT, 0u, rr, rl, cg->count + 2u));
        cg_emit(cg, b8g_insn(B8G_OP_MOVI, dst, 0u, 0u, 1u));
        return;
      case SL_OP_GE: /* !(rl < rr) */
        cg_emit(cg, b8g_insn(B8G_OP_MOVI, dst, 0u, 0u, 0u));
        cg_emit(cg, b8g_insn(B8G_OP_BLT, 0u, rl, rr, cg->count + 2u));
        cg_emit(cg, b8g_insn(B8G_OP_MOVI, dst, 0u, 0u, 1u));
        return;
      default:
        cg->error = true;
        return;
    }
  }
}

static bool cg_eval_const_expr(const b8g_cg_t *cg, int expr_idx, int64_t *out) {
  if (expr_idx < 0 || expr_idx >= cg->prog->expr_count) return false;
  const sl_expr_t *e = &cg->prog->exprs[expr_idx];
  if (e->kind == SL_E_NUM) { *out = e->num; return true; }
  if (e->kind == SL_E_VAR) {
    if (strcmp(e->name, "B8G_TARGET_ISA") == 0) { *out = 1; return true; }
    if (strcmp(e->name, "B8G_TARGET_C11") == 0) { *out = 0; return true; }
    if (strcmp(e->name, "B8G_TARGET_JS") == 0)  { *out = 0; return true; }
    return cg_lookup_const(cg, e->name, out);
  }
  if (e->kind == SL_E_BIN) {
    int64_t l = 0, r = 0;
    if (!cg_eval_const_expr(cg, e->left, &l) || !cg_eval_const_expr(cg, e->right, &r))
      return false;
    switch (e->op) {
      case SL_OP_EQ: *out = (l == r) ? 1 : 0; return true;
      case SL_OP_NE: *out = (l != r) ? 1 : 0; return true;
      default: return false;
    }
  }
  return false;
}

static void cg_emit_stmt(b8g_cg_t *cg, int stmt_idx) {
  if (stmt_idx < 0 || stmt_idx >= cg->prog->stmt_count || cg->error) return;
  const sl_stmt_t *s = &cg->prog->stmts[stmt_idx];

  switch (s->kind) {
    case SL_S_BLOCK:
      for (int i = 0; i < s->count; ++i) cg_emit_stmt(cg, s->stmts[i]);
      return;

    case SL_S_LET: {
      uint32_t r = cg_alloc_local(cg, s->name);
      cg_emit_expr(cg, s->init_expr, r, 10u);
      return;
    }

    case SL_S_ASSIGN: {
      uint32_t r = 0;
      if (!cg_lookup_var(cg, s->name, &r)) {
        fprintf(stderr, "stealify-to-b8g: assign to unknown var '%s'\n", s->name);
        cg->error = true;
        return;
      }
      cg_emit_expr(cg, s->val_expr, r, 10u);
      return;
    }

    case SL_S_FIELD_ASSIGN: {
      uint32_t off = 0;
      if (!cg_lookup_field_offset(cg, s->field, &off)) {
        fprintf(stderr, "stealify-to-b8g: assign to unknown field '%s.%s'\n", s->name, s->field);
        cg->error = true;
        return;
      }
      cg_emit_expr(cg, s->val_expr, 10u, 10u);
      cg_emit(cg, b8g_insn(B8G_OP_MOVI, 15u, 0u, 0u, 0u));
      cg_emit(cg, b8g_insn(B8G_OP_CST, 10u, 0u, 15u, off));
      return;
    }

    case SL_S_IF: {
      /* Compile-time dead-branch elimination (replaces C #ifdef!) */
      int64_t cval = 0;
      if (cg_eval_const_expr(cg, s->cond_expr, &cval)) {
        if (cval != 0) cg_emit_stmt(cg, s->then_stmt);
        else if (s->else_stmt >= 0) cg_emit_stmt(cg, s->else_stmt);
        return;
      }
      cg_emit_expr(cg, s->cond_expr, 10u, 10u);
      cg_emit(cg, b8g_insn(B8G_OP_MOVI, 15u, 0u, 0u, 0u));
      uint32_t br_false = cg_emit(cg, b8g_insn(B8G_OP_BEQ, 0u, 10u, 15u, 0u));
      cg_emit_stmt(cg, s->then_stmt);
      if (s->else_stmt >= 0) {
        uint32_t jmp_end = cg_emit(cg, b8g_insn(B8G_OP_JMP, 0u, 0u, 0u, 0u));
        cg->code[br_false] = b8g_insn(B8G_OP_BEQ, 0u, 10u, 15u, cg->count);
        cg_emit_stmt(cg, s->else_stmt);
        cg->code[jmp_end] = b8g_insn(B8G_OP_JMP, 0u, 0u, 0u, cg->count);
      } else {
        cg->code[br_false] = b8g_insn(B8G_OP_BEQ, 0u, 10u, 15u, cg->count);
      }
      return;
    }

    case SL_S_WHILE: {
      uint32_t loop_pc = cg->count;
      cg_emit_expr(cg, s->cond_expr, 10u, 10u);
      cg_emit(cg, b8g_insn(B8G_OP_MOVI, 15u, 0u, 0u, 0u));
      uint32_t br_exit = cg_emit(cg, b8g_insn(B8G_OP_BEQ, 0u, 10u, 15u, 0u));
      cg_emit_stmt(cg, s->body_stmt);
      cg_emit(cg, b8g_insn(B8G_OP_JMP, 0u, 0u, 0u, loop_pc));
      cg->code[br_exit] = b8g_insn(B8G_OP_BEQ, 0u, 10u, 15u, cg->count);
      return;
    }

    case SL_S_FOR: {
      if (s->init_stmt >= 0) cg_emit_stmt(cg, s->init_stmt);
      uint32_t loop_pc = cg->count;
      uint32_t br_exit = 0;
      bool has_cond = (s->cond_expr >= 0);
      if (has_cond) {
        cg_emit_expr(cg, s->cond_expr, 10u, 10u);
        cg_emit(cg, b8g_insn(B8G_OP_MOVI, 15u, 0u, 0u, 0u));
        br_exit = cg_emit(cg, b8g_insn(B8G_OP_BEQ, 0u, 10u, 15u, 0u));
      }
      cg_emit_stmt(cg, s->body_stmt);
      if (s->step_stmt >= 0) cg_emit_stmt(cg, s->step_stmt);
      cg_emit(cg, b8g_insn(B8G_OP_JMP, 0u, 0u, 0u, loop_pc));
      if (has_cond) {
        cg->code[br_exit] = b8g_insn(B8G_OP_BEQ, 0u, 10u, 15u, cg->count);
      }
      return;
    }

    case SL_S_RETURN:
      if (s->val_expr >= 0) cg_emit_expr(cg, s->val_expr, 0u, 10u);
      cg_emit(cg, b8g_insn(B8G_OP_RET, 0u, 0u, 0u, 0u));
      return;

    case SL_S_EXPR:
      cg_emit_expr(cg, s->val_expr, 10u, 10u);
      return;
  }
}

static bool stealify_compile_prog_to_b8g(const sl_ast_prog_t *prog,
                                         b8g_bin_export_t *out_exports,
                                         uint32_t *out_export_count,
                                         uint32_t *out_code,
                                         uint32_t *out_code_len) {
  if (!prog || !out_exports || !out_export_count || !out_code || !out_code_len) {
    return false;
  }

  b8g_cg_t *cg = (b8g_cg_t *)calloc(1u, sizeof(b8g_cg_t));
  if (!cg) return false;
  cg->prog = prog;

  uint32_t fn_pcs[SL_AST_MAX_FUNCS];
  uint32_t export_count = 0;

  for (uint32_t i = 0; i < prog->func_count && !cg->error; ++i) {
    const sl_ast_func_t *fn = &prog->funcs[i];
    fn_pcs[i] = cg->count;
    cg->var_count = 0;
    for (uint32_t p = 0; p < fn->param_count && p < 6u; ++p) {
      snprintf(cg->var_names[cg->var_count], 64u, "%s", fn->params[p].name);
      cg->var_regs[cg->var_count] = p + 1u; /* r1..r6 */
      cg->var_count++;
    }
    cg->next_local_reg = (fn->param_count < 6u) ? (fn->param_count + 1u) : 7u;

    cg_emit_stmt(cg, fn->body_stmt);
    /* Ensure function always ends with RET */
    if (cg->count == fn_pcs[i] ||
        ((cg->code[cg->count - 1u] >> 26) & 0x3Fu) != B8G_OP_RET) {
      cg_emit(cg, b8g_insn(B8G_OP_RET, 0u, 0u, 0u, 0u));
    }

    if (fn->exported && export_count < B8G_BIN_MAX_EXPORTS) {
      memset(&out_exports[export_count], 0, sizeof(out_exports[export_count]));
      snprintf(out_exports[export_count].name, sizeof(out_exports[export_count].name), "%s", fn->name);
      out_exports[export_count].pc = fn_pcs[i];
      out_exports[export_count].insn_len = cg->count - fn_pcs[i];
      export_count++;
    }
  }

  /* Patch all CALL instructions to exact target function PCs */
  for (uint32_t k = 0; k < cg->patch_count && !cg->error; ++k) {
    bool resolved = false;
    for (uint32_t i = 0; i < prog->func_count; ++i) {
      if (strcmp(prog->funcs[i].name, cg->patch_target[k]) == 0) {
        cg->code[cg->patch_pc[k]] = b8g_insn(B8G_OP_CALL, 0u, 0u, 0u, fn_pcs[i]);
        resolved = true;
        break;
      }
    }
    if (!resolved) {
      fprintf(stderr, "stealify-to-b8g: unresolved call target '%s'\n", cg->patch_target[k]);
      cg->error = true;
    }
  }

  bool ok = !cg->error;
  if (ok) {
    *out_export_count = export_count;
    *out_code_len = cg->count;
    if (cg->count > 0u) {
      memcpy(out_code, cg->code, cg->count * sizeof(uint32_t));
    }
  } else {
    *out_export_count = 0u;
    *out_code_len = 0u;
  }

  free(cg);
  return ok;
}

static inline bool stealify_compile_source_to_b8g(const char *src,
                                                  b8g_bin_export_t *out_exports,
                                                  uint32_t *out_export_count,
                                                  uint32_t *out_code,
                                                  uint32_t *out_code_len) {
  if (!src || !out_exports || !out_export_count || !out_code || !out_code_len) {
    return false;
  }
  sl_ast_prog_t *prog = (sl_ast_prog_t *)calloc(1u, sizeof(sl_ast_prog_t));
  if (!prog) return false;
  bool ok = sl_parse_mts_source(src, prog) &&
            stealify_compile_prog_to_b8g(prog, out_exports, out_export_count,
                                         out_code, out_code_len);
  free(prog);
  return ok;
}

static bool stealify_compile_to_b8g_isa(const char *mts_path, const char *out_b8g_path) {
  sl_ast_prog_t *prog = (sl_ast_prog_t *)calloc(1u, sizeof(sl_ast_prog_t));
  if (!prog) return false;
  if (!sl_parse_mts_file(mts_path, prog)) {
    free(prog);
    return false;
  }

  b8g_bin_export_t exports[B8G_BIN_MAX_EXPORTS];
  uint32_t *code = (uint32_t *)calloc(B8G_BIN_MAX_INSNS, sizeof(uint32_t));
  if (!code) {
    free(prog);
    return false;
  }
  uint32_t export_count = 0;
  uint32_t code_len = 0;

  bool ok = stealify_compile_prog_to_b8g(prog, exports, &export_count, code, &code_len);
  if (ok) {
    FILE *fp = fopen(out_b8g_path, "wb");
    if (!fp) {
      fprintf(stderr, "stealify-cc (b8g-b8g): failed to write %s\n", out_b8g_path);
      ok = false;
    } else {
      uint32_t hdr[2] = { B8G_BIN_MAGIC, export_count };
      ok = (fwrite(hdr, sizeof(uint32_t), 2u, fp) == 2u) &&
           (export_count == 0u ||
            fwrite(exports, sizeof(b8g_bin_export_t), export_count, fp) == export_count) &&
           (fwrite(&code_len, sizeof(uint32_t), 1u, fp) == 1u) &&
           (code_len == 0u ||
            fwrite(code, sizeof(uint32_t), code_len, fp) == code_len);
      fclose(fp);
      if (ok) {
        printf("[stealify-cc] AST -> native b8g-b8g Mem-Container (0 C, 0 LLVM): %s (%u exports, %u insns)\n",
               out_b8g_path, (unsigned)export_count, (unsigned)code_len);
      }
    }
  }

  free(code);
  free(prog);
  return ok;
}

