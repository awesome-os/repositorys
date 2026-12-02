# `bootstrap-c/` — Deterministic Freestanding C11 Bootstrap Headers

> **AUTO-GENERATED** by [`interface/stealify-lang/stamp-bootstrap-c.mts`](../interface/stealify-lang/stamp-bootstrap-c.mts) — **DO NOT EDIT BY HAND**.

`interface/stealify-lang/` is the single source of truth. These headers are pure freestanding C11 (zero Node, zero libc, zero `#define` constant macros) so bare-metal UEFI, kernel, and sysroot targets compile with zero runtime dependency on JS/TS.

## Stamped Files

| Stamped File | StealifyLang Source | Source SHA-512 (16 hex) |
| :--- | :--- | :--- |
| `bootstrap-c/include/b8g-consts.h` | `interface/stealify-lang/constants.mts` | `sha512:7e7364424d5efc33` |
| `bootstrap-c/include/b8g-isa-ops.h` | `interface/stealify-lang/constants.mts` | `sha512:7e7364424d5efc33` |
| `bootstrap-c/include/b8g-lattice-tables.h` | `interface/stealify-lang/stamp-bootstrap-c.mts` | `sha512:983174851033f8ef` |
| `bootstrap-c/include/b8g-fb-tables.h` | `interface/stealify-lang/display-tables.mts` | `sha512:3fc9e69e87cd0eef` |
| `bootstrap-c/include/b8g-abi-types.h` | `interface/stealify-lang/abi-schema.mts` | `sha512:4968fc7a36bfa756` |
| `bootstrap-c/include/b8g-lattice-eval.h` | `interface/stealify-lang/stamp-bootstrap-c.mts` | `sha512:983174851033f8ef` |
| `bootstrap-c/README.md` | `interface/stealify-lang/stamp-bootstrap-c.mts` | `sha512:983174851033f8ef` |

## Drift Verification & Re-stamping

```sh
# Re-stamp all 7 files deterministically (LF line endings):
node interface/stealify-lang/stamp-bootstrap-c.mts

# Fail-fast drift check (exits 0 if all 7 files match byte-for-byte, 1 otherwise):
node interface/stealify-lang/stamp-bootstrap-c.mts --check
```
