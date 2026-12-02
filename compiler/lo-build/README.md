# `compiler/lo-build` — Sovereign 5-OS Matrix Builder for AwesomeOs `lo`

Zero Makefiles, zero WSL, zero platform-specific C++ build hacks. Compiles our unified `lo` host binary + all `b8g-lo-abi.h` native modules across the **5-OS release matrix** (`win64`, `linux-x64`, `linux-arm64`, `macos-arm64`, `android-arm64`) using self-hosted `b8g-cc.exe` (`-std=c11 -O2 -Wall -Wextra -Wpedantic -Werror`), with optional direct linking against upstream **`libv8_monolith`** (`dup_v8 = 0 B`).

## Commands

```powershell
# Inspect the 5-OS release matrix
node compiler\lo-build\lo-build.mts --plan

# Build & verify native win64 release bundle (lo-win64.exe + 5 DLLs + SHA256SUMS.txt + --bus gate)
node compiler\lo-build\lo-build.mts --build --target=win64

# Embed upstream libv8_monolith directly into lo
node compiler\lo-build\lo-build.mts --build --target=win64 --v8-lib=path\to\libv8_monolith.a

# Build full 5-OS matrix (cross-compiles targets with installed sysroots)
node compiler\lo-build\lo-build.mts --build --target=all
```

## Release Outputs (`compiler/out/lo-release/<target>/`)
- `lo-<target>[.exe]` — Single unified host binary (`--bus`, `--isolate`, `--watch`, `--loadFromCas`, `-p`)
- `b8g-display-win32.dll`, `whp-linux.dll`, `b8g-wasi.dll`, `vk-probe.dll`, `b8g-web-slab.dll` (`.so` / `.dylib` on POSIX)
- `SHA256SUMS.txt` + `lo-release.manifest.json`
