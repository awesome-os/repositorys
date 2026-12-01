# AwesomeOs Licensing Guide

AwesomeOs uses a **two-tier + commercial dual-license** model designed to maximize open ecosystem adoption of the `b8g` architecture while preventing cloud providers from reselling the AwesomeOs HyperScaler as a competing managed service without a commercial agreement.

---

## 1. Two-Tier License Matrix

| Scope | License | Permitted Use |
| :--- | :--- | :--- |
| **Freestanding Architecture Specs & C11 ABI Headers** (`kernel/b8g-abi.h`, `sysroot/include/`, `STEALIFYLANG` specs) | **`BSD-3-Clause`** | Unrestricted open-source use, hardware/driver implementation, and interoperability. |
| **HyperScaler, VMM, Display, Compiler & Control Plane** (`compiler/`, `interface/kernel/`, `interface/display/`, `interface/shells/`, `interface/ai-sandboxes/`) | **`BSL 1.1` (10-Year Change Date → `BSD-3-Clause`)** | Free for personal, academic, research, and **internal production use** by any individual or company. **Excludes** offering AwesomeOs to third parties as a hosted, managed, or cloud service (IaaS/PaaS/SaaS) without a commercial license. |
| **Cloud / Managed Service Providers & Enterprise OEMs** | **Commercial License** | Full rights to offer hosted/managed cloud services, custom SLAs, and OEM distribution. Contact Licensor (`Frank Lemanschik`, `https://github.com/awesome-os`). |

---

## 2. 10-Year Conversion Guarantee

Every version of the Licensed Work under [`LICENSE`](./LICENSE) automatically converts to the permissive **`BSD-3-Clause`** license **10 years** after its initial public release date (`2036-12-01` for `v1.0`), ensuring long-term open-source preservation of the architecture.

---

## 3. Third-Party Components

Upstream third-party works (such as LLVM 22 under Apache-2.0 with LLVM Exception, `distributions/try-omarchy-windows` under MIT, or QEMU under GPL-2.0) remain strictly governed by their respective upstream licenses.
