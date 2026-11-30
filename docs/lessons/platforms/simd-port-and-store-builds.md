---
id: platforms/simd-port-and-store-builds
title: Porting x86 SIMD to ARM, and a store build with no menus
area: platforms
kind: technique
status: merged
date: 2026-11-01
tasks: [earlier]
tags: [arm, neon, android, store build]
what: FEMFX on a phone and a tennis store bundle.
why: Phones run ARM.
how: See the body.
source: thread lesson file lessons/simd-port-and-store-builds.md
---

## The lesson as written by its thread

Tested 2026-11-01 on khymera-engine (FEMFX on a Poco F5 Pro, tennis store bundle).

### 1. x86 intrinsics on ARM with SIMDe
- Put every `#include <*mmintrin.h>` behind ONE header. On x86 include the real
  headers; elsewhere `#define SIMDE_ENABLE_NATIVE_ALIASES` and include
  `simde/x86/avx2.h`, `fma.h`, `sse4.2.h`. The `_mm_*` names then just work.
- Include it before any code that `#define __AVX2__` by hand, or SIMDe decides
  the CPU has native AVX2 and pulls in headers that don't exist on ARM.
- `(__m128i&)someM128` casts are fine on x86 (its vector types are may_alias)
  but undefined on NEON. Compile with `-fno-strict-aliasing` off x86, also for
  every file that includes the library's inline headers.
- Vendor only the headers the build reports (`-H`), with the licence.
- Test without the phone: `apt install g++-aarch64-linux-gnu qemu-user`, build
  statically, run under `qemu-aarch64`. To tell a port bug from rounding,
  build the x86 version through SIMDe's plain C (`SIMDE_NO_NATIVE`): if it
  drifts from native x86 as much as ARM does, the drift is rounding.

### 2. Store bundles (.aab) without Gradle
- `aapt2 link --proto-format`, move `AndroidManifest.xml` to `manifest/`, add
  `dex/` and `lib/<abi>/`, zip as the base module, `bundletool build-bundle`,
  sign with `jarsigner` (apksigner is APK only).
- Play's target API rises every 31 August (36 since 2026). Keep it one constant.
- Keys: random password in a chmod 600 file beside the keystore; hand it to
  keytool/jarsigner with `:env`, to bundletool with `file:`. Never on argv.

### 3. Test the shipping build on the device
"Compile out developer tools" skipped every module's `renderUi()`, but the
player menus were laid out there too: the store build started with no menu.
Developer builds can't catch this. Run the exact build players get, and give
hooks shared by dev and player code an explicit flag (`playerUi()`).

From the thread lesson file lessons/simd-port-and-store-builds.md.
