# SIMDe, vendored

The 22 headers FEMFX needs (`simde/x86/{mmx,sse,sse2,sse3,ssse3,sse4.1,sse4.2,avx,avx2,fma}.h`
and the `simde/*.h` common headers they include) and `COPYING` are copied
unchanged from <https://github.com/simd-everywhere/simde> at tag v0.8.2
(commit 71fd833d9666141edcd1d3c109a80e228303d8d7), MIT licence (`hedley.h`:
CC0). Everything else (the ARM/WebAssembly/MIPS front ends, tests, build
files) is left out.

Why: AMD FEMFX is written in x86 SSE/AVX2/FMA intrinsics. On every other
CPU (arm64 phones, Apple silicon, later WebAssembly) SIMDe gives the same
`_mm_*` / `_mm256_*` names built from NEON, so FEMFX compiles unchanged.
The only file that includes it is
`external/FEMFX/amd_femfx/inc/Vectormath/kke_simd.h`; x86 builds keep the
compiler's own intrinsics and never see SIMDe.

Off x86 FEMFX and everything that includes its headers is built with
`-fno-strict-aliasing` (`KKE_FEMFX_SIMD_FLAGS`, top-level CMakeLists.txt):
AMD's code reinterprets `__m128` as `__m128i` through casts, which x86's
own vector types allow (`may_alias`) and NEON's types do not.

WebAssembly (web builds with FEMFX, docs/WEB.md "Soft bodies"): FEMFX is
built with `SIMDE_NO_NATIVE` there, because WebAssembly's one vector type
`v128_t` would make `__m128` and `__m128i` the same type and FEMFX overloads
on the two; clang still turns SIMDe's plain vector code into WebAssembly
SIMD (`-msimd128`). FEMFX keeps `-ffast-math` but adds `-fhonor-nans
-fhonor-infinities` on the web: SIMDe's plain-C paths need them.

To check the port on a PC: build FEMFX with `-DKKE_FEMFX_FORCE_SIMDE
-DSIMDE_NO_NATIVE -fno-strict-aliasing` (SIMDe's plain C paths on x86) and
compare `kke_physics_lab` with the native build; the numbers differ only by
float rounding (docs/ANDROID.md "FEMFX on phones").

To update: copy the same headers and `COPYING` from a newer tag (add any
new `simde/*.h` an arm64 compile of FEMFX reports missing), change the tag
above, and rebuild the `android-arm64` preset.
