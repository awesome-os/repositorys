# Omarchy Concept Window Manager — 24-bit RGBA Win32 & Terminal Tech Preview

> **Tech Preview for the Omarchy Team:** An ultra-fast, zero-bloat **Omarchy Concept Window Manager** running directly inside the terminal and on a freestanding 24-bit RGBA linear framebuffer (`b8g-fb.h` + Kitty Graphics APC + Win32 native) — booting from cold start to live interactive desktop in **`8.7 ms`** (`0.78 ms` microkernel).

---

## What This Tech Preview Demonstrates

Instead of requiring an `8 GB` disk image, Electron, Chromium, or heavy X11/Wayland stacks just to render an Omarchy-grade tiling experience, this preview runs the **exact same declarative Omarchy/Hyprland shell** across **both** a modern terminal (Kitty/Ghostty/WezTerm/ANSI) and a `195 KB` native Win32 24-bit RGBA window:

- **Sub-Millisecond Microkernel Boot:** `omarchy.wasm` (`14.1 KB`) boots 3 nested `.b8g` capability volumes (`lattice`, `vmm`, `display`) in **`0.78 ms`** — **zero libc, zero HTTP IPC, zero Electron**.
- **True 24-bit RGBA + Kitty Graphics APC in the Terminal & Framebuffer:** Streams live 32-bit RGBA graphics (`\x1b_Gf=32,...`) directly over our freestanding `kernel/boot/b8g-fb.h` renderer (identical to bare-metal UEFI GOP!).
- **5 Built-In Omarchy Themes (`< 1 ms` live switch):** `tokyo-night`, `catppuccin`, `gruvbox`, `nord`, `rose-pine` — switch via **`F2`**, clicking the Waybar theme pill, clicking cards in **WS3**, or typing `theme gruvbox`.
- **3 Clickable Hyprland Workspaces (`Alt+1` / `Alt+2` / `Alt+3`):**
  - **`WS1`:** Interactive `omarchy@b8g>` shell over your mounted `/home/omarchy/Projects` volume (`help`, `ls`, `cat`, `theme`, `ws`, `menu`, `neofetch`, `clear`, `exit`) + B8G-GPU / Lattice 24-bit RGBA telemetry tile.
  - **`WS2`:** Omarchy System / Btop / 7 OASIS VirtIO Bus dashboard.
  - **`WS3`:** Interactive Omarchy Theme Gallery.
- **Floating Omarchy / Walker Launcher Menu:** Press **`F1`** or **`Alt+Space`** (or click `F1 MENU` in Waybar).
- **Built-In `< 1 ms` Lossless Screenshot:** Press **`F12`** anytime to dump the exact `1024×640` 32-bit BGRX framebuffer to `compiler\out\boot\omarchy-desktop.bmp`.

---

## Launch the Tech Preview

```powershell
# Default on Windows 11: launches straight into the 1024x640 24-bit RGBA Win32 desktop
node demos\omarchy\24-bit-RGBA-Win32\launch.mts

# Terminal-only Kitty Graphics mode
node demos\omarchy\24-bit-RGBA-Win32\launch.mts --display=kitty

# Headless benchmark mode
node demos\omarchy\24-bit-RGBA-Win32\launch.mts --headless
```

---

## Looking for Full 1-to-1 Arch Linux + Hyprland Omarchy 4.5.0?

For the full unmodified Arch Linux kernel + C++ Hyprland Omarchy 4.5.0 desktop on Windows (also managed cleanly via `.awesome-oci/` CAS), see [`distributions/win-omarchy/`](../../../distributions/win-omarchy/README.md).
