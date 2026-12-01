# 01 — Getting Started: Why AwesomeOs Exists & The 3 Core Cycles

> **Keep it simple:** As a user, you write and audit plain **StealifyLang** (`.mts`), compile
> with `stealify-build`, and inspect/boot `.b8g` with `b8g-ls` & `b8g-boot`. Raw systems
> tooling (`b8g-cc`) and deep kernel specs live in [Chapter 03](./03-boot-and-internals.md)
> and [`ARCHITECTURE.md`](../ARCHITECTURE.md) — or let any LLM audit the whole ~13k-line
> codebase directly in seconds.

---

## 1. Why Every Piece Exists

Traditional stacks split software across tarballs, `.deb`/`.msi`, Docker layers, `.dll`/`.so`,
V8 heap snapshots, file extensions, `chmod +x` bits, and custom FFI layers. AwesomeOs collapses
all of them into **four small, orthogonal primitives**:

| Primitive | What It Is | What It Replaces |
| :--- | :--- | :--- |
| **StealifyLang (`.mts`)** | Erasable TypeScript with machine scalars (`i32`–`u64`, `f64`), zero `@` decorators | Write once: runs directly in Node.js **and** compiles straight to native `.b8g` (`0` C, `0` LLVM). |
| **`.b8g` Volume / Executable** | One immutable, 64-byte-aligned binary slab (`B8G_VTABLE_MAGIC_V3`) | Tarballs, shared libs, initramfs, and brittle V8 heap snapshots. Passive = Volume; with `b8g-lattice` = runnable Container. |
| **Flat OCI 1.1 CAS + `b8g-ls`** | Flat `blobs/sha512/<sha>` with 4 byte-detected kinds (`bin` · `txt` · `exe` · `vol`) | File-extension guessing, `chmod +x` drift, and separate package managers (`holo-pm` removed). Richer types live in OCI `mediaType` / `annotations`. |
| **Aligned `b8g-boot-*`** | Shared freestanding boot core (`kernel/boot/b8g-boot.h`) + materialize-if-needed editions | Separate FFI layers (`holo-ffi` removed) and distro base images. Materialize only the edition you use. |

---

## 2. The 3 Core Cycles

### Cycle 1 — Build & Content-Addressed Storage (Author → Compile → Store)

```text
  src.mts (StealifyLang)
     │
     ├──► stealify-build <src.mts> <out.b8g> [--embed=child:child.b8g]
     │       └──► self-contained .b8g Volume
     │              ├─ exe : exported functions (init, readiness, main, ...)
     │              ├─ vol : nested child .b8g containers (e.g. lattice.b8g, node.b8g)
     │              ├─ txt : UTF-8 configs / JSON metadata
     │              └─ bin : opaque non-executable binary assets
     │
     └──► b8g-build --target=b8g-b8g <src.mts> --module=M --out=D
             └──► Flat OCI 1.1 CAS (blobs/sha512/<sha>, --cas / --store=flat)
```

Every blob is classified from its **actual bytes** (never its filename extension):
- `txt` — UTF-8 text (safe to `cat`, diff, grep)
- `bin` — raw non-executable data (`NX`)
- `exe` — runnable code (`B8GI`, `b8g.fn.v1`, PE `MZ`, `\x7fELF`, `\0asm`)
- `vol` — mountable/nested B8G Volume (`0x42384733`), the content-addressed equivalent of a directory

---

### Cycle 2 — Execution & Zero-Zombie Lifecycle (Gate → Materialize → Run → Wipe)

```text
  .b8g Container
     │
     ▼  1. SHA-512 verify (fail closed on 1-bit tamper)
     ▼  2. b8g-lattice admissibility gate: P_eff = P_caller ⊓ P_req
     ▼  3. b8g_kernel_materialize() ──► isolated B8G_ARENA_V1 + cap table
     │
     ├─► init()              (must return non-zero)
     ├─► readiness(caps)     (must return non-zero)
     ├─► main() / <method>() (Tier-1 W^X x86_64 JIT or b8g-cpu)
     │     └─► nested vol children materialized inside b8g-kernel & released
     ├─► preStop()
     └─► dispose()
     │
     ▼  4. b8g_kernel_release() ──► RAM zeroed in place, generation bumped (0 zombies)
```

---

### Cycle 3 — Auto-Snapshot & $O(1)$ Rollback (Btrfs Seed + CoW Diff)

```text
  Immutable Seed .b8g  (like a Btrfs read-only seed subvolume / OCI base layers)
         │
         ├──► Runnable Container = Seed .b8g + b8g-lattice + writable B8G_ARENA_V1 RAM
         │
         └──► Auto-Snapshot (arena-checkpoint.v3 OCI Referrer)
                └─ stores ONLY changed SHA-512 blobs / 64-byte arena deltas
                   ├─ Clone / migrate to another node: O(1) digest reference
                   └─ Rollback to previous good state: O(1) manifest swap
```

---

## 3. Try the Full Flow in 30 Seconds

Run from the repository root (`E:\awesome-os-repositorys`):

```powershell
$bin  = '.\compiler\out\oci\bin'
$boot = '.\compiler\out\boot'

# 1. Build a child .b8g Volume (lattice.b8g) and embed it inside init.b8g (prints live over B8G-SI!)
& "$bin\stealify-build.exe" .\sysroot\lattice.mts "$boot\lattice.b8g"
& "$bin\stealify-build.exe" .\docs\examples\js-b8g-print.mts "$boot\init.b8g" "--embed=lattice:$boot\lattice.b8g"

# 2. Inspect content-typed entries (`exe` + `txt` b8g.lattice + nested `vol`) with b8g-ls
& "$bin\b8g-ls.exe" "$boot\init.b8g"

# 3. Diff & create a CoW Code Snapshot (`b8g-diff` / `b8g-snapshot` / `--restore`)
& "$bin\b8g-diff.exe" "$boot\lattice.b8g" "$boot\init.b8g"
& "$bin\b8g-snapshot.exe" "$boot\lattice.b8g" "$boot\init.b8g" "$boot\delta.b8g"
& "$bin\b8g-snapshot.exe" --restore "$boot\lattice.b8g" "$boot\delta.b8g" "$boot\restored.b8g"

# 4. Boot natively on your host (enforces 7-axis b8g-lattice!)
& "$bin\b8g-boot.exe" "$boot\init.b8g"

# 5. Materialize a 30 KB FROM-scratch Linux OCI image and run LIVE in wslc (or Docker)
& "$bin\b8g-boot.exe" --libcontainer "$boot\init.b8g" --out="$boot\awesome-os-wslc.tar"
wslc load -i "$boot\awesome-os-wslc.tar"
wslc run --rm awesome-os:b8g

# 6. Materialize a bootable bare-metal UEFI ISO (GOP status bar + interactive [r]/[l]/[q] shell)
& "$bin\b8g-boot.exe" --uefi "$boot\init.b8g" --out="$boot\awesome-os.iso"

# 7. Materialize a 14 KB WebAssembly boot adapter for browsers / Workers / WASI
& "$bin\b8g-boot.exe" --web --out="$boot\b8g-boot.wasm"
```

---

## 4. Orthogonal `.b8g` vs. Central `.awesome-oci` GNU-Style Tools

AwesomeOs separates **`.b8g` Volume/ISA tools** (`compiler/b8g-build/`) from **OCI 1.1 central CAS tools** (`compiler/oci/`), sharing one root `.awesome-oci/` store (`index.json` + `blobs/sha512/`) and the same familiar GNU verbs:

| Verb | `.b8g` Format (`compiler/b8g-build/`) | Central `.awesome-oci` CAS (`compiler/oci/`) |
| :--- | :--- | :--- |
| **`ls`** | `node compiler\b8g-build\b8g-ls.mts <file.b8g> [-r]` | `node compiler\oci\oci-ls.mts` |
| **`find`** | `node compiler\b8g-build\b8g-find.mts <file.b8g> [pat] [--kind=exe]` | `node compiler\oci\oci-find.mts <pat>` |
| **`grep`** | `node compiler\b8g-build\b8g-grep.mts <file.b8g> <pat>` | `node compiler\oci\oci-grep.mts <pat>` |
| **`add`** | `stealify-build <src.mts> <out.b8g> [--embed=...]` | `node compiler\oci\oci-cas-add.mts --scan` / `--add <unit>` / `--verify` |
| **`ingest`** | *(materialized from central CAS or `.mts`)* | `node compiler\oci\oci-cas-add.mts --ingest-dir <dir> --ref <name> [--index-only]` |

> **Two-Stage External Ingest (`--index-only` → full materialize):** Run `--ingest-dir D:\Sectium --ref sectium/display-win64 --index-only` first to SHA-512-index & byte-classify (`exe`/`bin`/`txt`/`vol`) all files into `.awesome-oci/index.json` with zero GB duplication so StealifyLang, `b8g-build`, and `oci-{ls,find,grep}` can immediately query and repack them; drop `--index-only` later to materialize the blobs into `.awesome-oci/blobs/sha512/`.

Next: **[Chapter 02 — StealifyLang, JS/TS & Node/V8 Boot →](./02-stealify-and-js.md)**
