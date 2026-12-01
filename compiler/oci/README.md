# `compiler/oci/` — Centralized OCI 1.1 CAS & Manifest Tooling

Clean boundary separating **OCI 1.1 Image Layout / Central `.awesome-oci` CAS** from **`compiler/b8g-build/`** (`.b8g` Volume & StealifyLang ISA compilation).

## Contents

- [`oci-core.mts`](./oci-core.mts) — Shared central `.awesome-oci/` OCI 1.1 Image Layout reader.
- [`oci-ls.mts`](./oci-ls.mts) · [`oci-find.mts`](./oci-find.mts) · [`oci-grep.mts`](./oci-grep.mts) — GNU-style StealifyLang CLI tools for listing, finding, and searching linked manifests/blobs in `.awesome-oci/`.
- [`oci-cas-add.mts`](./oci-cas-add.mts) — Rolling CAS migration & outer `index.json` linker (`--scan`, `--add <unit-dir>`, `--verify`, `--skip-corrupt`). Consolidates scattered `.awesome-oci` sub-stores into the single root `e:\awesome-os-repositorys\.awesome-oci\` store.
- [`oci-b8g-manifest.schema.json`](./oci-b8g-manifest.schema.json) — Unified OCI 1.1 + B8G manifest schema (`volume.v1`, `component.v3`, `toolchain.v1`, `arena-checkpoint.v3`).
- [`oci-index.json`](./oci-index.json) — Toolchain OCI 1.1 index.
- [`include/`](./include/) — Materialized C11 OCI/CAS headers consumed by `compiler/b8g-build/b8g-build.c` (to be progressively replaced by pure StealifyLang `.mts` utilities + reversible template-literal C materialization).

## Common Commands

```powershell
# Rolling migration: link all valid nested .awesome-oci units into root .awesome-oci/index.json
node compiler\oci\oci-cas-add.mts --scan --skip-corrupt

# Link a single OCI unit into central CAS
node compiler\oci\oci-cas-add.mts --add kernel\.awesome-oci\ring-dispatch

# Index an external directory (e.g. D:\Sectium) by SHA-512 without duplicating GBs of blobs yet
node compiler\oci\oci-cas-add.mts --ingest-dir D:\Sectium --ref sectium/display-win64 --index-only

# Materialize all blobs of that external directory into central .awesome-oci/blobs/sha512/ later
node compiler\oci\oci-cas-add.mts --ingest-dir D:\Sectium --ref sectium/display-win64

# Verify every manifest & blob SHA-512/SHA-256 digest in central .awesome-oci/
node compiler\oci\oci-cas-add.mts --verify
```
