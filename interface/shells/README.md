# `interface/shells/` — Unified Desktop & WDM Concepts on `b8g/display/sectium`

All major Linux/POSIX desktop & toolkit shells share one zero-Node contract ([`shell-core.mts`](./shell-core.mts)) backed by `b8g/display/sectium` (`display-tag.mts`) and `interface/vmm/` — making existing dotfiles & configs directly reusable and portable across Windows, Linux, Android, and Web:

| Concept | Module | Native Config Reused | Layout Model |
| :--- | :--- | :--- | :--- |
| **Hyprland (Win / Linux)** | [`hyprland/hyprland-shell.mts`](./hyprland/hyprland-shell.mts) | `hyprland.conf` (`bind =`, `gaps_in/out`, `border_size`, `monitor =`) | Tiling BSP |
| **Hyprland (macOS WDM)** | [`hyprland/hyprland-macos.mts`](./hyprland/hyprland-macos.mts) | Same unmodified `hyprland.conf` (`SUPER` → `Cmd`/`Option`, `CGEventTap`, `VK_EXT_metal_surface`, `Virtualization.framework` + `CAPSET_GFXSTREAM`) | Tiling BSP |
| **GNOME / Mutter** | [`gnome/gnome-shell.mts`](./gnome/gnome-shell.mts) | `gsettings set ...` (`omakub` & `dconf` themes + keybindings) | Dynamic workspaces + top bar |
| **KDE Plasma / KWin** | [`kde/kde-shell.mts`](./kde/kde-shell.mts) | `kwinrc` / `kdeglobals` / `kglobalshortcutsrc` INI | Floating/tiling panels + KWin |
| **Qt QPA** | [`qt/qt-qpa-shell.mts`](./qt/qt-qpa-shell.mts) | `qt6ct.conf` (`QT_QPA_PLATFORM=b8g-sectium`) | QWindow surface tree |
