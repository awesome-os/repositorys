# `awesome-os-rolling-base` — Universal Distro Rolling Base & Package Projector

> **Arch without Arch · Nix without Nix · Debian without Debian**

`distributions/rolling-base/` is the single canonical rolling base distribution for AwesomeOs. Instead of duplicating gigabytes of legacy packages (`chromium`, `electron`, `gcc`, `llvm`, `nodejs`, `python`, `qemu`, `mesa-llvmpipe`, `man-db`, `systemd` initramfs) across every Linux distribution image, `awesome-os-rolling-base` pins **one** minimal `.awesome-oci/` CAS base (`~21 MB` total vs `~7.1 GB` legacy — **`99.7%` bloat eliminated**) and projects native package-manager metadata so upstream distro tools run unmodified:

| Target Ecosystem | Projector Output | What It Unlocks |
| :--- | :--- | :--- |
| **Arch / Omarchy / CachyOS** | `var/lib/pacman/local/<pkg>-<ver>/desc` | `pacman` / `yay` / Omarchy scripts see all heavy base packages as already satisfied and only install tiny leaf apps |
| **NixOS / Flakes** | `nix/nix-store-projection.json` | Maps `.awesome-oci/blobs/` directly to `/nix/store/<hash>-<pkg>` with atomic `.b8g` rollback — zero `nix-daemon` |
| **Debian / Ubuntu** | `var/lib/dpkg/status` | `apt` / `dpkg` resolves dependencies against virtual `Provides:` stanzas without pulling `2+ GB` of redundant base packages |

## Usage

```powershell
# Inspect rolling-base pins and bloat reduction
node distributions/rolling-base/rolling-base.mts

# Emit Arch (pacman), Nix (/nix/store), and Debian (dpkg) projections
node distributions/rolling-base/rolling-base.mts --project=all
```
