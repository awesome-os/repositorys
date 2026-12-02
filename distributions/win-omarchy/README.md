# `distributions/win-omarchy` — Real 1-to-1 Arch Linux + Hyprland Omarchy 4.5.0 on Windows

`win-omarchy` is the AwesomeOs distribution for running the **real, unmodified 1-to-1 Arch Linux `7.2.15` + Hyprland Omarchy 4.5.0 Desktop** on Windows 11 over `WinHvPlatform.dll` (WHPX), managed cleanly inside our central `.awesome-oci/blobs/sha256/` CAS — with **zero `TryOmarchy.exe` installer**, **zero WSL2**, and **zero Hyper-V Manager UAC prompts**.

Built to inherit [`distributions/rolling-base/`](../rolling-base/README.md) so heavy legacy packages can progressively be replaced by our `21.26 MB` AwesomeOs rolling base.

## Quick Start

```powershell
# 1. Inspect cached / pinned SHA-256 artifacts in .awesome-oci/
node distributions\win-omarchy\launch.mts --plan

# 2. Fetch & SHA-256 verify Omarchy 4.5.0 (first run only, resumable)
node distributions\win-omarchy\launch.mts --fetch

# 3. Boot the real Arch + Hyprland Omarchy 4.5.0 desktop with your host workspace shared
node distributions\win-omarchy\launch.mts --boot --share=.
```

Inside Omarchy, mount your shared Windows folder at any time:
```bash
sudo mkdir -p /mnt/host && sudo mount -t 9p -o trans=virtio hostshare /mnt/host
```

> Looking for the ultra-fast **`8.7 ms` native 24-bit RGBA / Kitty terminal concept window manager**? See [`demos/omarchy/24-bit-RGBA-Win32/`](../../demos/omarchy/24-bit-RGBA-Win32/README.md).
