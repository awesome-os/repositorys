/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-build.c - Native C11 Holo Compiler & OCI 1.1 CAS Tool.
 *
 * Zero PowerShell, zero Node, zero Zig, zero OpenSSL. Compiles cleanly with
 * plain LLVM clang (`-std=c11 -O2 -Wall -Wextra -Wpedantic -Werror`) and uses
 * `oci-index.json` as the single source of truth.
 */
#include "host-util.h"
#include "../oci/include/sha512.h"
#include "../oci/include/oci-index.h"
#include "../oci/include/oci-gate.h"
#include "../oci/include/inspect-component.h"
#include "../oci/include/oci-build.h"
#include "../oci/include/oci-volume.h"
#include "../oci/include/oci-diff.h"
#include "../oci/include/oci-run.h"
#include "../oci/include/oci-stamp.h"

static const char *holo_basename(const char *p) {
  const char *s1 = strrchr(p, '/');
  const char *s2 = strrchr(p, '\\');
  const char *b = (s1 > s2) ? s1 : s2;
  return b ? b + 1 : p;
}

static int dispatch_build_args(const char *root, int argc, char **argv, int start) {
  const char *src = NULL, *mod = NULL, *out = NULL, *target = NULL;
  bool is_volume = false;
  g_cas_store_dir = getenv("HOLO_CAS_STORE");
  g_cas_flat_only = false;
  for (int i = start; i < argc; ++i) {
    if (strcmp(argv[i], "--volume") == 0) is_volume = true;
    else if (strcmp(argv[i], "--store=flat") == 0) g_cas_flat_only = true;
    else if (strncmp(argv[i], "--cas=", 6) == 0) g_cas_store_dir = argv[i] + 6;
    else if (strncmp(argv[i], "--target=", 9) == 0) target = argv[i] + 9;
    else if (strncmp(argv[i], "--module=", 9) == 0) mod = argv[i] + 9;
    else if (strncmp(argv[i], "--out=", 6) == 0) out = argv[i] + 6;
    else if (!src) src = argv[i];
  }
  if (is_volume) {
    if (!src || !out) {
      fprintf(stderr, "usage: b8g-build --volume <file> --out=<oci-dir>\n");
      return 1;
    }
    return cmd_oci_build_volume(src, out);
  }
  if (!src || !mod || !out) {
    fprintf(stderr, "usage: b8g-build [--target=b8g-b8g|b8g-si|v8] <src.c|src.cpp|src.mts> --module=<name> --out=<dir>\n");
    return 1;
  }
  if (target && strcmp(target, "b8g-b8g") == 0) return cmd_oci_build_b8g_isa(src, mod, out);
  if (target && strcmp(target, "v8") == 0) return cmd_oci_build_v8(src, mod, out);
  if (target && strcmp(target, "b8g-si") == 0) return cmd_oci_build_b8g_si(root, src, mod, out);
  return cmd_oci_build(root, src, mod, out);
}

static inspect_fmt_t parse_inspect_fmt(int argc, char **argv, int start) {
  for (int i = start; i < argc; ++i) {
    if (strcmp(argv[i], "--mts") == 0) return INSPECT_FMT_MTS;
    if (strcmp(argv[i], "--ts") == 0) return INSPECT_FMT_TS;
  }
  return INSPECT_FMT_JSON;
}

int main(int argc, char **argv) {
  char root[512], idx_path[640], llvm_bin[640];
  host_discover_root(root, sizeof(root));

  /* Multicall argv[0] dispatch: b8g-build, stealify-build, b8g-run, b8g-inspect, b8g-ls, b8g-boot, b8g-diff, b8g-snapshot */
  const char *prog = (argc > 0 && argv[0]) ? holo_basename(argv[0]) : "b8g-build";
  if (strncmp(prog, "b8g-run", 7) == 0) {
    if (argc < 3) { fprintf(stderr, "usage: b8g-run <oci-dir> <method> [args...]\n"); return 1; }
    return cmd_oci_run(argv[1], argv[2], argc - 3, argv + 3);
  }
  if (strncmp(prog, "b8g-inspect", 11) == 0) {
    if (argc < 2) { fprintf(stderr, "usage: b8g-inspect <oci-dir | lib> [module] [--ts|--mts]\n"); return 1; }
    const char *mod = (argc >= 3 && argv[2][0] != '-') ? argv[2] : NULL;
    return cmd_inspect_component(argv[1], mod, parse_inspect_fmt(argc, argv, 2));
  }
  if (strncmp(prog, "b8g-ls", 6) == 0) {
    if (argc < 2) { fprintf(stderr, "usage: b8g-ls <oci-dir | file.b8g | cas-dir>\n"); return 1; }
    return cmd_oci_ls(argv[1]);
  }
  if (strncmp(prog, "b8g-boot", 8) == 0) {
    return cmd_holo_boot(root, argc, argv, 1);
  }
  if (strncmp(prog, "b8g-diff", 8) == 0) {
    if (argc < 3) { fprintf(stderr, "usage: b8g-diff <old.b8g> <new.b8g>\n"); return 1; }
    return cmd_b8g_diff(argv[1], argv[2]);
  }
  if (strncmp(prog, "b8g-snapshot", 12) == 0) {
    return cmd_b8g_snapshot(argc, argv, 1);
  }
  if (strncmp(prog, "stealify-build", 14) == 0 || strncmp(prog, "b8g-build", 9) == 0) {
    bool is_subcmd = (argc >= 2 && (
        strcmp(argv[1], "diff") == 0 || strcmp(argv[1], "snapshot") == 0 ||
        strcmp(argv[1], "boot") == 0 || strcmp(argv[1], "ls") == 0 ||
        strcmp(argv[1], "build") == 0 || strcmp(argv[1], "run") == 0 ||
        strcmp(argv[1], "pack-vol") == 0 || strcmp(argv[1], "pack-iso") == 0 ||
        strcmp(argv[1], "pack-oci-tar") == 0 || strcmp(argv[1], "inspect") == 0 ||
        strcmp(argv[1], "gate") == 0 || strcmp(argv[1], "bootstrap") == 0 ||
        strcmp(argv[1], "check") == 0 || strcmp(argv[1], "pack-oci") == 0 ||
        strcmp(argv[1], "stamp") == 0));
    if (!is_subcmd) {
      bool is_oci_build = false;
      for (int i = 1; i < argc; ++i) {
        if (strncmp(argv[i], "--out=", 6) == 0 || strncmp(argv[i], "--module=", 9) == 0 ||
            strncmp(argv[i], "--target=", 9) == 0 || strcmp(argv[i], "--volume") == 0) {
          is_oci_build = true;
          break;
        }
      }
      if (is_oci_build) return dispatch_build_args(root, argc, argv, 1);
      if (argc < 3) { fprintf(stderr, "usage: %s <src.mts> <out.b8g> [--embed=<name>:<file>...]\n", prog); return 1; }
      return cmd_pack_vol(argv[1], argv[2], argc - 3, argv + 3);
    }
  }

  if (argc < 2) {
    printf("usage: b8g-build <bootstrap [dir] | check [--verify-cas] | pack-oci <dir> | pack-vol <src.mts> <out.b8g> | pack-iso <efi> <vol.b8g> <out.iso> | pack-oci-tar <elf> <vol.b8g> <out.tar> | stamp <in.b8g> --target=<exe|elf|wasm|iso|tar> [-o <out>] | boot [--uefi|--libcontainer] <vol.b8g|src.mts> [--out=F] | ls <oci|vol.b8g|cas> | diff <old.b8g> <new.b8g> | snapshot [--restore] <seed.b8g> <next|diff.b8g> <out.b8g> | gate <file.c> | build <src> --module=M --out=D | inspect <oci|lib> [M] [--ts|--mts] | run <oci> <method> [args...]>\n");
    return 1;
  }
  if (strcmp(argv[1], "stamp") == 0) {
    return oci_cmd_stamp(argc, argv);
  }
  if (strcmp(argv[1], "boot") == 0) {
    return cmd_holo_boot(root, argc, argv, 2);
  }
  if (strcmp(argv[1], "ls") == 0) {
    if (argc < 3) { fprintf(stderr, "usage: b8g-build ls <oci-dir | file.b8g | cas-dir>\n"); return 1; }
    return cmd_oci_ls(argv[2]);
  }
  if (strcmp(argv[1], "diff") == 0) {
    if (argc < 4) { fprintf(stderr, "usage: b8g-build diff <old.b8g> <new.b8g>\n"); return 1; }
    return cmd_b8g_diff(argv[2], argv[3]);
  }
  if (strcmp(argv[1], "snapshot") == 0) {
    return cmd_b8g_snapshot(argc, argv, 2);
  }
  if (strcmp(argv[1], "build") == 0) return dispatch_build_args(root, argc, argv, 2);
  if (strcmp(argv[1], "run") == 0) {
    if (argc < 4) { fprintf(stderr, "usage: b8g-build run <oci-dir> <method> [args...]\n"); return 1; }
    return cmd_oci_run(argv[2], argv[3], argc - 4, argv + 4);
  }
  if (strcmp(argv[1], "pack-vol") == 0) {
    if (argc < 4) { fprintf(stderr, "usage: b8g-build pack-vol <src.mts> <out.b8g> [--embed=<name>:<file>...]\n"); return 1; }
    return cmd_pack_vol(argv[2], argv[3], argc - 4, argv + 4);
  }
  if (strcmp(argv[1], "pack-iso") == 0) {
    if (argc < 5) { fprintf(stderr, "usage: b8g-build pack-iso <BOOTX64.EFI> <init.b8g> <out.iso>\n"); return 1; }
    return cmd_pack_iso(argv[2], argv[3], argv[4]);
  }
  if (strcmp(argv[1], "pack-oci-tar") == 0) {
    if (argc < 5) { fprintf(stderr, "usage: b8g-build pack-oci-tar <b8g-boot.elf> <init.b8g> <out.tar>\n"); return 1; }
    return cmd_pack_oci_tar(argv[2], argv[3], argv[4]);
  }
  if (strcmp(argv[1], "inspect") == 0) {
    if (argc < 3) { fprintf(stderr, "usage: b8g-build inspect <oci-dir | lib> [module] [--ts|--mts]\n"); return 1; }
    const char *mod = (argc >= 4 && argv[3][0] != '-') ? argv[3] : NULL;
    return cmd_inspect_component(argv[2], mod, parse_inspect_fmt(argc, argv, 3));
  }

  snprintf(idx_path, sizeof(idx_path), "%s%scompiler%soci%soci-index.json",
           root, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR);
  bool is_bootstrap = (strcmp(argv[1], "bootstrap") == 0);
  resolve_llvm_bin(llvm_bin, sizeof(llvm_bin), root, !is_bootstrap);

  if (strcmp(argv[1], "gate") == 0) {
    if (argc < 3) { fprintf(stderr, "b8g-build gate: missing <file.c>\n"); return 1; }
    const char *target = "x86_64-windows-msvc";
    bool fs = false;
    for (int i = 3; i < argc; ++i) {
      if (strncmp(argv[i], "--target=", 9) == 0) target = argv[i] + 9;
      else if (strcmp(argv[i], "--freestanding") == 0) fs = true;
    }
    return cmd_gate(root, llvm_bin, argv[2], target, fs);
  }

  oci_manifest_t m;
  if (!load_oci_index(idx_path, &m)) {
    fprintf(stderr, "b8g-build: failed to load %s\n", idx_path);
    return 1;
  }
  if (is_bootstrap) {
    char def_out[640];
    snprintf(def_out, sizeof(def_out), "%s%scompiler%sout", root, HOLO_SEP_STR, HOLO_SEP_STR);
    holo_mkdir(def_out);
    snprintf(def_out, sizeof(def_out), "%s%scompiler%sout%soci", root, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR);
    return cmd_bootstrap(&m, root, idx_path, llvm_bin, (argc >= 3) ? argv[2] : def_out);
  }
  if (strcmp(argv[1], "check") == 0) {
    return cmd_check(&m, llvm_bin, (argc >= 3 && strcmp(argv[2], "--verify-cas") == 0));
  }
  if (strcmp(argv[1], "pack-oci") == 0) {
    if (argc < 3) { fprintf(stderr, "b8g-build pack-oci: missing <out-dir>\n"); return 1; }
    return cmd_pack_oci(&m, idx_path, llvm_bin, argv[2]);
  }
  fprintf(stderr, "b8g-build: unknown command '%s'\n", argv[1]);
  return 1;
}
