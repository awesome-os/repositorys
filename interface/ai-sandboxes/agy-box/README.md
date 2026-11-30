# `interface/ai-sandboxes/agy-box/` — Unmodified `agy` in a B8G Box

Runs the **unmodified** official Antigravity CLI (`agy` linux-amd64 **musl**, static non-PIE ELF64,
Go 1.28 + boringcrypto) as a B8G Runnable Container: seed `.b8g` Volume + `b8g-lattice` + writable
`B8G_ARENA_V1`. We never touch its logic — we only offer the interfaces it consumes.

## Seed (black-box, from the official installer)

| File | Source |
| :--- | :--- |
| `seed/agy-linux-amd64-musl` *(gitignored, 252 MB)* | `curl -fsSL https://antigravity.google/cli/install.sh` → manifest `linux_amd64_musl` (SHA-512 verified) |
| `seed/linux_amd64_musl.manifest.json` | release manifest (version, url, sha512) |
| `seed/docs/*.md` | published docs (`antigravity.google/docs/*.md`) |
| `seed/cli/*.txt` | documented `--help` of every subcommand / verb |
| `seed/syscall-profile.json` | `strace -ff`, per-PID image attribution (child tools excluded) |
| `seed/tui-protocol.json` (+ `.raw`) | PTY capture of TUI start-up escape sequences |
| `seed/agy-surface.json` | **merged interface manifest** (`node extract-surface.mts`) |

## The Four Interface Planes You Can Offer

```
            ┌──────────────── agy (unmodified) ────────────────┐
 A. TUI     │ terminal bytes  ⇄  command channel (ttyS0/Kitty) │
 B. Prog.   │ ACP JSON-RPC / stream-json NDJSON  ⇄  stdio      │
 C. Tools   │ MCP stdio/http  ⇄  B8G sandboxes as MCP servers  │
 D. OS      │ 75 Linux syscalls  ⇄  facade → B8G-SI ring verbs │
            └──────────────────────────────────────────────────┘
```

### A. TUI plane (terminal protocol actually emitted)
- Alt screen `?1049h`, cursor hide `?25l`, bracketed paste `?2004h`
- **Synchronized output** probe `CSI ?2026$p`, **grapheme clusters** probe `CSI ?2027$p`
- **Kitty keyboard protocol**: query `CSI ?u`, push flags `CSI >5u` (disambiguate + report all keys as escapes)
- OSC 11 background-colour query (light/dark theme), OSC 7501 (vendor)
- Truecolor SGR, sixel/kitty-graphics: none at start-up
- 48 slash commands · 29 keybindings (action IDs like `cli.cycle_mode`, `confirm.yes`) · 33 `settings.json` keys → see `agy-surface.json#/tui`

⇒ Offer: a `command`-channel terminal that answers DA/`?u`/OSC 11/`$p` and speaks Kitty KKP —
exactly the `kitty-ink-sink` contract.

### B. Programmatic plane (no TUI needed)
- `agy acp --stdio` — Agent Client Protocol JSON-RPC over stdio (`--process-per-session`, `--worker`)
- `agy -p --input-format stream-json --output-format stream-json` — one NDJSON turn per line
- `--settings '<json>'` per-session, `--mode plan|auto|accept-edits`, `--sandbox`

⇒ Offer: ACP/NDJSON over `B8G_ARENA_V1` `STREAM_PUSH/PULL` — native fit for the dual NDJSON
`command` channel; the TUI becomes optional.

### C. Tool plane
- `agy mcp add <name> <cmd|url>` (stdio or http) — B8G sandboxes (`native-ai-sandbox`) become agent tools.

### D. OS plane (75 syscalls observed for agy itself)
Dominant: `futex`, `nanosleep`, `epoll_pwait`, `newfstatat`, `fcntl`, `read`, `rt_sigaction`, `openat`.
Network: only `AF_INET/AF_INET6` → `:53` (DNS) and `:443` (TLS done in-process).
Spawns (children excluded from profile): `git`, `xdg-open` (OAuth), `dbus-send`/`xprop` (desktop probe).

| Linux syscalls | B8G mapping |
| :--- | :--- |
| `clock_gettime`, `nanosleep`, epoll timeouts | `TIME_NOW` |
| `getrandom` | `ENTROPY` |
| `exit_group` | `RELEASE` |
| fd 0/1/2, `ioctl` | `STREAM_*` on `command` channel |
| read-only `openat`/`statx`/`getdents64` | `CAS_READ` |
| writes, `fdatasync`, `flock` (`~/.gemini`, SQLite) | CoW arena delta → `arena-checkpoint.v3` |
| `socket`/`connect` :53/:443 | lattice-gated egress `STREAM_*` (remote only, never B8G016) |
| `execve`/`clone`/`wait4`/`pidfd_*` | `b8g_kernel_materialize` sibling `.b8g` |
| `futex`, `clone`(thread), `rt_sig*`, `mmap`, `sched_*` | inside the box arena |

## Regenerate

```powershell
node interface/ai-sandboxes/agy-box/extract-surface.mts
```
