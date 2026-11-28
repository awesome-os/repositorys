# B8G-Kernel Intefaces
This is Representations so mapped out Interfaces for the Legacy Ecosystems
Raw users do directly depend on ../../kernel/b8g-abi.h this exists only for compat.

## Minimal Vertical Slice (`example/`)
Pure C11 end-to-end proof connecting `demo-component.c` (linking against nothing, exporting
`COMPONENT_MODULE(demo, ...)`) through `host-bridge.c` and a constant-time bitmask guard into
`kernel/b8g-kernel.c`:

```powershell
cd example
clang -std=c11 -Wall -Wextra -Wpedantic -Werror -I../../../../kernel ../../../../kernel/b8g-kernel.c demo-component.c host-bridge.c -o host-bridge.exe
.\host-bridge.exe
```
