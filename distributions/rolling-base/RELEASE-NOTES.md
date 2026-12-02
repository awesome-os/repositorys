# AwesomeOs Rolling Base Release

Reproducible CI-verified release built from `awesome-os/repositorys` and published to `awesome-os/awesome-oci`.

## Included Artifacts
- `lo-win64.exe` — Single unified native host (`--bus`, `--isolate`, `--watch` shadow-copy hot-reload, `--loadFromCas`, `-p`)
- 5 `b8g-lo-abi.h` VirtIO Bus DLLs: `b8g-display-win32.dll`, `whp-linux.dll`, `b8g-wasi.dll`, `vk-probe.dll`, `b8g-web-slab.dll`
- `rolling-base.manifest.json` — Universal Arch (`pacman`), Nix (`/nix/store`), and Debian (`dpkg`) rolling-base pins
- `SHA256SUMS.txt` + `lo-release.manifest.json`

Zero libc bloat, zero Electron, zero HTTP IPC — gated by `text-lint.mts`, `blast-triplet.mts`, `holo-swarm-streams.mts`, and `lo-win64.exe --bus`.
