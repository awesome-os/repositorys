# SystemDev (`lo` / `stealify-linker`) vs. JS Dev (Userland) Boundary

> **Core Invariant:** Never mix `lo` with Node.js. `lo` is the low-level SystemDev StealifyLang runtime and dynamic in-RAM linker (`stealify-linker`); everything above it (ergonomic StealifyLang, `<html-display>`, shells, distributions, and Node-compat apps) is pointer-free JS Dev Userland.

---

## 1. Why This Separation Exists

Most modern runtimes blur systems programming and application programming into one tangled layer — forcing JS developers to fight native C++ addons, `node-gyp`, `child_process.spawn()`, and platform-specific DLL paths, while forcing systems engineers to carry 80 MB of legacy `libuv`/npm baggage.

AwesomeOs splits the two worlds cleanly at **`b8g-lo-abi.h`**:

```mermaid
flowchart TB
  subgraph R3["Ring-3 · JS Dev Userland (Zero Pointers, Zero FFI)"]
    APPS["Apps · Shells (Hyprland/GNOME/KDE/Qt) · <html-display>"]
    DISTS["distributions/rolling-base/ · distributions/github-runner/"]
  end

  subgraph BOUNDARY["stealify-linker Boundary (host-lo.mts / host-runtime.mts)"]
    CAPS["Capability Objects: display · vm · oci · wasi · hil"]
  end

  subgraph R1["Ring-1 · SystemDev (lo + b8g-lo-abi.h · 572 KB Total)"]
    DISP["b8g-display-win32.dll (195 KB · 24-bit RGBA + Kitty)"]
    VMM["whp-linux.dll (145 KB · 64-bit WHP + virtio-mmio)"]
    WASI["b8g-wasi.dll (121 KB · b8g-kernel + B8G-SI + WASI)"]
    GPU["vk-probe.dll (110 KB · Vulkan 1.4 CAPSET_GFXSTREAM)"]
  end

  R3 --> BOUNDARY --> R1
```

---

## 2. SystemDev Layer (Ring-1: `lo` + C11 `.dll`/`.so`)

**Who works here:** Kernel, hypervisor, GPU, display, and compiler engineers.

- **Runtime / Task Manager:** `lo` (single V8 host binary providing `setTimeout`, `setInterval`, event loop, `dlopen`/`dlsym`, and V8 Fast API bindings — zero `systemd`, zero `child_process`, zero `node.exe`).
- **4-Symbol C11 Contract (`interface/kernel/b8g-lo-abi.h`):**
  - `b8g_mod_info()` — returns `B8G_LO_ABI_MAGIC` (`0x33564742`), capability mask, and OCI ref.
  - `b8g_mod_init(arena_ptr, arena_bytes)` — attaches to the shared 64-byte-aligned `B8G_ARENA_V1` (`SharedArrayBuffer`).
  - `b8g_mod_step(op, arg)` — zero-copy fast-path call (`< 10 ns` overhead).
  - `b8g_mod_close()` — deterministic teardown.
- **Zero Subprocesses:** All 4 core native modules (`b8g-display-win32.dll`, `whp-linux.dll`, `b8g-wasi.dll`, `vk-probe.dll`) link into **one process address space** and pass pointers (like the raw `1024×640` BGRX framebuffer) directly in RAM with **0 `spawn()`, 0 pipes, and 0 pixel copies**.
- **Legacy `.node` Bridge:** If a SystemDev needs to load an existing N-API `.node` addon inside `lo`, use [`interface/stealify-lang/lo-node-abi/`](../interface/stealify-lang/lo-node-abi/).

---

## 3. JS Dev Userland Layer (Ring-3: Ergonomic StealifyLang / Web / Node-Compat)

**Who works here:** UI, desktop shell, DevOps, AI agent, and application developers.

- **Zero Pointers, Zero FFI, Zero `node:*`:** Userland modules in `interface/display/`, `interface/shells/`, and `distributions/` write clean, modern TypeScript and declarative HTML5 `<html-*>` tags.
- **Capability-Gated by Default:** Every capability (`fs`, `net`, `proc`, `display`, `oci`, `hil`) is explicitly granted through [`interface/stealify-lang/capability-matrix.mts`](../interface/stealify-lang/capability-matrix.mts) — fail-closed (`B8G_CAP_DENIED`) with zero ambient authority.
- **Swappable Bootstrap:** During development on stock hosts, [`interface/stealify-lang/host-node.mts`](../interface/stealify-lang/host-node.mts) acts as the single isolated Node bootstrap adapter. When running inside `lo` / `sectium-es`, [`interface/stealify-lang/host-runtime.mts`](../interface/stealify-lang/host-runtime.mts) switches automatically to [`interface/stealify-lang/host-lo.mts`](../interface/stealify-lang/host-lo.mts).

---

## 4. Verification

```powershell
# Verify all 4 SystemDev B8G DLLs link cleanly in ONE process (0 spawn, 0 pipe, 0 copy)
.\compiler\out\boot\lo-verify.exe

# List all registered lo C-ABI modules from distributions/rolling-base
node interface\stealify-lang\lo-loader.mts

# Confirm 0 direct node:* imports in JS Dev Userland (interface/kernel, display, shells, distributions)
git grep -n "from 'node:" interface/kernel/ interface/display/ interface/shells/ distributions/
```
