# `holo-pm`

`holo-pm` is the package manager interface that wraps the native **OCI 1.1 delivery layer** (`holo-build`, `holo-inspect`, and `holo-run`).

Instead of shipping opaque tarballs or `node_modules` trees, `holo-pm` resolves, verifies, and runs content-addressed OCI 1.1 modules and idiomatic JS/TS bindings directly from source or CAS storage.

## References

- [JS/TS Quickstart](../../docs/JS-TS-QUICKSTART.md) — building, inspecting, and running StealifyLang/TS modules as OCI 1.1 artifacts.
- [Compiler Overview](../../compiler/README.md) — `holo-build`, `holo-inspect`, `holo-run`, and the native compilation pipeline.
