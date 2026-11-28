# AwesomeOs User Guide — Why Everything Exists & The 3 Core Cycles

> **Keep it simple:** As a user, you write and audit plain **StealifyLang** (`.mts`), compile
> with `stealify-cc`, and inspect/boot `.b8g` with `b8g-ls` & `b8g-boot`. Raw systems tooling
> (`b8g-cc`, `holo-compiler`) and deep kernel specs live in [`ARCHITECTURE.md`](../ARCHITECTURE.md)
> for tech geeks — or let any LLM audit the whole ~13k-line codebase directly in seconds.

---

## 1. Why Every Piece Exists (The 1-Minute Map)

Traditional OS stacks split software across a dozen incompatible formats (tarballs, `.deb`/`.msi`,
Docker layers, `.dll`/`.so`, V8 heap snapshots, file extensions, `chmod +x` bits, and custom FFI
bridges). AwesomeOs collapses all of them into **four small, orthogonal primitives**:

| Primitive | What It Is | Why It Exists (What It Replaces) |
| :--- | :--- | :--- |
| **StealifyLang (`.mts`)** | Erasable TypeScript with machine scalars (`i32`–`u64`, `f64`) and zero `@` annotations | Write once: runs directly in Node.js for fast dev **and** compiles straight to native `b8g-b8g` ISA (`0` C, `0` LLVM) or freestanding C11/V8. |
| **`.b8g` Volume / Executable** | One immutable, 64-byte-aligned binary slab (`B8G_VTABLE_MAGIC_V3`) | Replaces tarballs, shared libs, initramfs, and brittle V8 snapshots. Passive data = Volume (`.b8g`); with `b8g-policy` = runnable Container (`.b8g`). |
| **Flat OCI 1.1 CAS + `b8g-ls`** | Flat `blobs/sha512/<sha512>` store with 4 byte-detected kinds (`bin` · `txt` · `exe` · `vol`) | Replaces file-extension guessing, `chmod +x` drift, and separate package managers (`holo-pm` is not needed). Richer types live in OCI `mediaType` / `annotations`. |
| **Aligned `b8g-boot-*`** | Shared freestanding boot core (`kernel/boot/b8g-boot.h`) + materialize-if-needed editions | Replaces separate FFI subsystems (`holo-ffi`) and distro base images. Only materialize the edition you need (e.g. `b8g-boot-libcontainer` needs neither `b8g-boot.exe` nor `b8g-boot.efi`). |

---

## 2. The 3 Core Cycles

### Cycle 1 — Build & Content-Addressed Storage (Author → Compile → Store)

```text
  src.mts (StealifyLang)
     │
     ├──► holo-build --target=b8g-b8g ──► Flat OCI 1.1 CAS (blobs/sha512/<sha>)
     │       (0 C, 0 LLVM)                  ├─ txt : interface.v1+json
     │                                      ├─ exe : b8g.isa.v1 + per-fn b8g.fn.v1
     │                                      └─ vol : volume.b8g (auto-stamped at scale)
     │
     └──► holo-compiler pack-vol [--embed=child:child.b8g]
             │
             └──► single self-contained init.b8g
                    ├─ exe : exported functions (init, readiness, handleRequest, ...)
                    ├─ vol : nested child .b8g containers (e.g. policy.b8g, node.b8g)
                    ├─ txt : UTF-8 configs / JSON metadata
                    └─ bin : opaque read-only binary assets
```

- **Why 4 kinds (`bin` / `txt` / `exe` / `vol`)?** Every blob is classified from its **actual bytes**, never from its filename extension:
  - `txt` — valid UTF-8 text (safe to inspect, diff, grep)
  - `bin` — raw non-executable data (`NX`)
  - `exe` — runnable code (`B8GI`, `b8g.fn.v1`, PE `MZ`, `\x7fELF`, `\0asm`)
  - `vol` — mountable/nested B8G Volume (`0x42384733`), the content-addressed equivalent of a directory
- **Flexible storage drivers:** Use default local `dir`, `--cas=<store>` (NTFS/POSIX hardlink deduplication), or `--cas=<store> --store=flat` (zero local blob copies; `holo-run` resolves automatically).

---

### Cycle 2 — Execution & Zero-Zombie Lifecycle (Gate → Materialize → Run → Wipe)

```text
  .b8g Container
     │
     ▼  1. SHA-512 verify (fail closed on 1-bit tamper)
     ▼  2. b8g-policy admissibility gate: P_eff = P_caller ⊓ P_req
     │     (passive Volumes without policy are refused automatically)
     ▼  3. b8g_kernel_materialize() ──► isolated B8G_ARENA_V1 + cap table
     │
     ├─► init()                 (must return non-zero)
     ├─► readiness(cap_mask)    (must return non-zero)
     ├─► <method>(args...)      (Tier-1 W^X x86_64 JIT or b8g-cpu)
     │     └─► nested vol children materialized inside b8g-kernel & released!
     ├─► preStop()              (graceful drain)
     └─► dispose()              (resource cleanup)
     │
     ▼  4. b8g_kernel_release() ──► RAM zeroed in place, generation bumped
                                    (zombie processes are structurally impossible)
```

- **Zero `@` decorators:** Lifecycle hooks are plain `export function` names (`init`, `readiness`, `preStop`, `dispose`), and container traits are plain `export const` values (`CONTAINER_DISPLAY`, `CONTAINER_LOCALITY`, `CONTAINER_PERSONA`, `CONTAINER_LIFETIME`).
- **Composable nested `vol` containers:** On raw bare-metal B8G (no Windows/Linux host), `kernel/boot/b8g-boot.h` IS the in-kernel container spawner — it materializes embedded child `.b8g` Volumes (`kind = vol`, e.g. `policy.b8g` or a `--target=<arch>-b8g` `node.b8g`) directly inside `b8g-kernel` and releases them cleanly when done.

---

### Cycle 3 — Auto-Snapshot & $O(1)$ Rollback (Btrfs Seed + CoW Diff)

```text
  Immutable Seed .b8g  (like a Btrfs read-only seed subvolume / OCI base layers)
         │
         ├──► Runnable Container = Seed .b8g + b8g-policy + writable B8G_ARENA_V1 RAM
         │
         └──► Auto-Snapshot (arena-checkpoint.v3 OCI Referrer)
                └─ stores ONLY changed SHA-512 blobs / 64-byte arena deltas
                   ├─ Clone / migrate to another node: O(1) digest reference
                   └─ Rollback to previous good state: O(1) manifest swap
```

- **Why no brittle V8 heap-snapshot pipeline?** Because `.b8g` itself is an immutable, 64-byte-aligned CAS image. Warm-RAM checkpoints are simply copy-on-write diffs over the seed `.b8g`, self-deduplicating automatically across the CAS store.

---

## 3. One `.b8g`, Five Aligned `b8g-boot-*` Editions

Because AwesomeOs uses **one** internal format (`.b8g`), external worlds only ever see the thin
`b8g-boot-*` edition they actually need — no format confusion, no separate `holo-ffi` layer, and no distro bloat:

| Boot Target | Edition | What the Outside World Sees | Command |
| :--- | :--- | :--- | :--- |
| **1. Native Host** | `b8g-boot` *(materialized only if needed on host)* | Direct host execution (`b8g-cpu` / Tier-1 JIT, zero wrapper) | `b8g-boot init.b8g` |
| **2. Bare-Metal UEFI** | `b8g-boot-uefi` (`b8g-boot.efi`, `14.3 KB`) | Standard El Torito UEFI ISO (`awesome-os.iso` on Hyper-V / hardware) | `b8g-boot --uefi init.b8g --out=awesome-os.iso` |
| **3. Linux / libcontainer** | `b8g-boot-libcontainer` (`b8g-boot.elf`, `12.4 KB`) | Standard `23 KB` `FROM scratch` OCI `.tar` (`wslc` / Docker / K8s, `0` libc) | `b8g-boot --libcontainer init.b8g --out=awesome-os-wslc.tar` |
| **4. Node.js Host** | `b8g-boot-node` (`b8g-abi.node` + `holo-jit.dll`) | Normal ESM import (`import { b8g } from 'stealify-lang'`, `0` `node-gyp`) | *(Inverse: Node.js compiled for `--target=<arch>-b8g` ships as a composable `node.b8g` child `vol`)* |
| **5. V8 Isolate** | `b8g-boot-v8` (`--target=v8` `v8::CFunction`) | Direct V8 Fast-API binding (`0` `api.js` / `gen.js`) | `holo-build --target=v8 src.mts --module=m --out=out` |

---

## 4. Try the Full Flow in 30 Seconds

Run from the repository root (`E:\awesome-os-repositorys`):

```powershell
$bin  = '.\compiler\out\oci\bin'
$boot = '.\compiler\out\boot'

# 1. Pack a child .b8g Volume (policy.b8g) and embed it inside init.b8g
& "$bin\holo-compiler.exe" pack-vol .\sysroot\policy.mts "$boot\policy.b8g"
& "$bin\holo-compiler.exe" pack-vol .\docs\examples\js-lifecycle-service.mts "$boot\init.b8g" "--embed=policy:$boot\policy.b8g"

# 2. Inspect content-typed entries (`exe` + nested `vol`) with b8g-ls
& "$bin\b8g-ls.exe" "$boot\init.b8g"

# 3. Boot natively on your host (optional host edition)
& "$bin\b8g-boot.exe" "$boot\init.b8g"

# 4. Materialize a 23 KB FROM-scratch Linux OCI image and run LIVE in wslc (or Docker)
& "$bin\b8g-boot.exe" --libcontainer "$boot\init.b8g" --out="$boot\awesome-os-wslc.tar"
wslc load -i "$boot\awesome-os-wslc.tar"
wslc run --rm awesome-os:b8g

# 5. Materialize a bootable bare-metal UEFI ISO for Hyper-V / QEMU / USB
& "$bin\b8g-boot.exe" --uefi "$boot\init.b8g" --out="$boot\awesome-os.iso"
```

---

## Further Reading

- [`ARCHITECTURE.md`](../ARCHITECTURE.md) — Formal 4-unit DAG, `B8G-SI` verbs, `b8g-policy`, and `<arch>-b8g` targets
- [`JS-TS-QUICKSTART.md`](./JS-TS-QUICKSTART.md) — Inline ``b8g`...` `` and ``cc`...` `` tagged templates for JS/TS developers
- [`compiler/README.md`](../compiler/README.md) — Self-hosting LLVM 22 CAS bootstrap & `holo-*` multicall CLI reference
- [`kernel/README.md`](../kernel/README.md) — Freestanding `b8g-kernel`, `b8g-isa`, and `kernel/boot/`
