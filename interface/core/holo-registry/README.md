# holo-registry Interfaces
The Holo Registry is named like what it does so it Projects holographic representations of a Cas Index eg this mapping can get turned by holo-pm into materialized files like a git repo or worktreee checkout.

## Pre-Compiled Binary Index (`holo-index.h` / `holo-index.c`)
Zero-parse `mmap`-ready binary index (`B8gAbiHeader` + sorted 96-byte `(key_hash64, target_id, sha512[64], mirror_url)` records) acting as a distributed **Registry of OCI Registries**.

```powershell
..\..\..\compiler\out\oci\bin\b8g-cc.exe -std=c11 -Wall -Wextra -Wpedantic -Werror holo-index.c holo-index-test.c -o holo-index-test.exe
.\holo-index-test.exe
```
