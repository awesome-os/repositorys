---
name: b8g-swarm-streams
description: >-
  Hierarchical Swarm-of-Swarms orchestration for the clean awesome-os-repositorys 4-unit DAG
  (kernel, sysroot, compiler, interface, docs, distributions) using wedge (^) disjoint
  file-ownership proofs, B8G-SI STREAM_PUSH/PULL compression, b8g-lattice admissibility, and
  b8g-build 3-gate SHA-512 verification. Use when scaling multi-module ports or refactors beyond
  3-4 parallel workers.
---

# B8G Distributed Swarm-of-Swarms & Realtime Streams Skill

> **Target Monorepo:** `e:\awesome-os-repositorys` ([`ARCHITECTURE.md`](../../../ARCHITECTURE.md))  
> **Replaces:** Legacy `holo-distributed-swarm-streams` (`holo-ci` / `holo-v11` / 17-repo mirror matrix / `.b8p` packs).

---

## 1. Scaling Math: Hierarchical $O(\sqrt{N})$ Context

- **Flat Swarm ($1 \to N$):** Coordinator context saturates above $N \approx 5$ workers.
- **Hierarchical Swarm-of-Swarms ($1 \to K \to K \cdot M$):** Each Domain Sub-Coordinator owns one strictly disjoint DAG slice and emits **one** compact receipt (`StreamFrame` over `B8G_SI_OP_STREAM_PUSH` / structured summary) to the Root Coordinator.

```mermaid
flowchart TD
    ROOT["Root Coordinator (b8g-lattice Gate)"] --> SUB_K["b8g-kernel-sysroot (kernel/ + sysroot/ + bootstrap-c/)"]
    ROOT --> SUB_C["b8g-compiler (compiler/)"]
    ROOT --> SUB_I["b8g-interface (interface/)"]
    ROOT --> SUB_D["b8g-docs-dist (docs/ + distributions/)"]

    SUB_K --> W1["Leaf Worker (disjoint files)"]
    SUB_C --> W2["Leaf Worker (disjoint files)"]
    SUB_I --> W3["Leaf Worker (disjoint files)"]
    SUB_D --> W4["Leaf Worker (disjoint files)"]
```

---

## 2. The 5 Non-Negotiable Swarm Invariants

1. **Disjoint DAG Ownership (`wedge ^` Proof):**
   Before launching any parallel wave, partition target paths so:
   $$\forall i \ne j:\quad \text{OwnedFiles}(W_i) \cap \text{OwnedFiles}(W_j) = \emptyset$$
   If a shared ABI or stamped header changes (`sysroot/lattice.mts` → `bootstrap-c/include/b8g-lattice-eval.h`, or `kernel/b8g-abi.h`), run that producer in **Wave 1** and downstream consumers in **Wave 2** — or use `workspace: "share"` for isolated worktrees.
2. **Compact Stream Receipts (No 50 KB Log Dumps):**
   Leaf workers return only: changed file list, `b8g-build gate` SHA-512 pass/fail status, and exact test counts (`ktest`, `ctest`, `lattice-test`, `wtest`, `verify-stealify-suite.mts`). Full traces stay in local logs.
3. **Strict 4-Unit DAG Direction:**
   Every worker verifies its edits never introduce upward dependencies:
   - `kernel/` → zero deps (no libc, no OS headers, no `sysroot/`).
   - `sysroot/` → may depend only on `kernel/` (no `interface/`, no POSIX).
   - `interface/` → depends on `sysroot/` + `kernel/`; all `node:*` imports centralized in `interface/stealify-lang/host-node.mts`.
   - `compiler/` → pure C11 LLVM 22 (zero Zig, zero Node, zero PowerShell, zero OpenSSL).
4. **7-Axis `b8g-lattice` & Zero-HTTP-IPC (`B8G016`):**
   No worker may introduce `127.0.0.1` HTTP IPC servers, ambient host credentials, or `b8g-policy` legacy naming. All local IPC uses `B8G_ARENA_V1` rings (`STREAM_PUSH`/`STREAM_PULL`), OS named pipes, or virtio/stdio.
5. **Single-Commit Coordinator Integration:**
   - Leaf workers NEVER run `git add` or `git commit`.
   - Sub-Coordinators run their plane's C11 `-Werror` and StealifyLang parity checks.
   - Root Coordinator runs unified verification (`b8g-build check --verify-cas`, C11 suites, `verify-stealify-suite.mts`) and commits cleanly.

---

## 3. Canonical 5-Archetype Agent Topology (Disjoint `wedge ^` Cells)

Use these 5 typed archetypes when fanning out work in `e:\awesome-os-repositorys` (split into `<archetype>-a` / `<archetype>-b` with explicit disjoint sub-paths if scaling within one plane):

| Archetype | Disjoint Ownership Cell (`wedge ^`) | Mandatory Verification Gate |
| :--- | :--- | :--- |
| **`b8g-kernel`** | `kernel/**` (`b8g-abi.h`, `b8g-kernel.c`, `b8g-isa.h`, `b8g-cpu.c`, `boot/b8g-boot.h`, `uefi-boot.c`, `linux-boot.c`, `web-boot.c`) | `b8g-cc --target=<arch>-b8g` (4 targets) + `ktest.exe` (`-Werror`) + `b8g-build gate kernel\b8g-kernel.c --freestanding` |
| **`b8g-sysroot`** | `sysroot/**`, `bootstrap-c/**` (`b8g-si.h/.c`, `b8g-c.h`, `b8g-lattice.h`, `lattice.mts`, stamped headers) | `stamp-bootstrap-c.mts` + `ctest.exe` + `lattice-test.exe` (`-Werror`) |
| **`b8g-compiler`** | `compiler/**` (`b8g-cc`, `b8g-build`, `stealify-build`, `adapters/`, `oci-*.h`) | `b8g-build check --verify-cas` + `b8g-ls`/`b8g-diff`/`b8g-snapshot`/`b8g-boot` round-trip |
| **`b8g-interface`** | `interface/**` (`stealify-lang/`, `display/`, `ai-sandboxes/{agy-box,native-ai-sandbox}/`, `core/{b8g-kernel,wasi,chromium}/`) | `node docs\examples\verify-stealify-suite.mts` + `wtest.exe` + `sandbox.test.mts` + zero direct `node:*` outside `host-node.mts` |
| **`b8g-docs-dist`** | `AGENTS.md`, `ARCHITECTURE.md`, `docs/**`, `distributions/**`, `.agents/**` | All doc links & runnable `docs/examples/*.mts` verified; `distributions/` portable WHPX/virtio/Vulkan alignment |

---

## 4. Porting Playbook (Legacy `awesome-os` → Clean `awesome-os-repositorys`)

When porting a subsystem from `e:\awesome-os.git\worktrees\main` into `e:\awesome-os-repositorys`:
1. **Wave 0 (Audit & Strip):** Identify the minimal capability surface; drop `holo-*` wrappers, `.b8p` shims, `package.json`/`node_modules`, and `node:*` sprawl.
2. **Wave 1 (Core Primitives):** Land any kernel/sysroot/lattice/compiler primitives first (`b8g-kernel`, `b8g-sysroot`, `b8g-compiler`), re-stamp `bootstrap-c/include/*.h`, and verify `b8g-build gate` ABI hash.
3. **Wave 2 (Adapters & Docs):** Land `interface/` adapters (`b8g-interface`) and update `docs/01..03` + `examples/` (`b8g-docs-dist`) in parallel.
4. **Wave 3 (Gate & Commit):** Run the full C11 `-Werror` + StealifyLang parity suite from `AGENTS.md` §4, then make one atomic commit.
