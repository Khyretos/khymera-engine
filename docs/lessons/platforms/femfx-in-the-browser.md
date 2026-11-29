---
id: platforms/femfx-in-the-browser
title: x86 SIMD physics in the browser, and checking it is right
area: platforms
kind: technique
status: merged
date: 2026-11-02
tasks: [G11]
tags: [web, wasm, simd, femfx, simde]
what: FEMFX's x86 intrinsics ported to WebAssembly through SIMDe.
why: Soft bodies must run on the web build too.
how: "See the body: SIMDe translation, then compare results against the native build."
source: thread lesson file lessons/femfx-in-the-browser.md
---

## The lesson as written by its thread

### 1. Porting x86 intrinsics to WebAssembly through SIMDe
- WebAssembly has one 128-bit vector type, `v128_t`. If SIMDe uses it natively, `__m128` and `__m128i` become the same type, and any overloads on the two (`f(__m128)` and `f(__m128i)`) are redefinitions.
- Fix: `SIMDE_NO_NATIVE`. SIMDe then uses plain clang vector types, which stay distinct. clang still compiles their operations to WebAssembly SIMD with `-msimd128`.
- Every library in the build must agree on `-msimd128`. A vector passed between code built with and without it doesn't link. Put it in the global web flags.
- Jolt has its own switch for this (`USE_WASM_SIMD`): it compiles its SSE 4.2 code for the browser.

### 2. Fast math hides a bug only on some targets
- The same SIMDe code, built for x86 with `-DKHY_FEMFX_FORCE_SIMDE -DSIMDE_NO_NATIVE`, gave correct numbers. Built for WebAssembly, every stress read about 250000.
- Bisect the flags one at a time, and add each experiment's flags AFTER the existing ones (a later `-ffast-math` overrides an earlier `-fhonor-nans`).
  - Without `-ffast-math`: correct.
  - `-fno-reciprocal-math -fno-associative-math`: still wrong.
  - `-fhonor-nans -fhonor-infinities`: correct.
- So keep fast math and honour NaN and infinity on the web. SIMDe's plain-C fallbacks build masks and limits from them.
- Fast iteration: recompile only the library's files from `compile_commands.json` with the extra flags into a scratch folder, then replace the library in the original link line. Each experiment took about 3 minutes instead of a full rebuild.

### 3. Prove it with numbers, not a picture
- A headless lab tool (`khy_physics_lab`) linked for Node (`-sNODERAWFS=1 -sEXIT_RUNTIME=1`, enough `INITIAL_MEMORY`) runs the same tests as on the PC: resting stress, free fall, a crate shot at 18 m/s, fracture drops.
- Pass: resting stress within 0.2-1.3%, and piece counts within one or two.
- Watch for edges. The crate's break flips between 100000 and 110000 on the cloud's x86 and on WebAssembly, but just under 100000 on another x86 PC. A threshold sitting on a material's usual strength is a coin toss on any machine, not a port bug. Sweep the parameter (`LAB_BASES=...`) before blaming the platform.

### 4. Porting a Vulkan-only module to the GL tier
- The GL tier left the module out because it made its pipelines, textures and meshes on the Vulkan device.
- Moving each one to the RHI device was enough:
  - `Pipeline(app.gpu(), app.scenePass(), ..., tierShader(gl, "x.frag.spv"))`
  - `gpu().createTexture(...)` bound by `ref()`
  - `Mesh(rhi::Device&)`
  - `Application::retire` instead of the Vulkan renderer's (which is null on GL: that was the segfault).
- Modules that draw nothing GPU-side (camera, ImGui panels) must also say `drawsOnGlTier() = true`, or the game loses its camera there.

### 5. Order of two physics engines in one step
- To make one engine's pushes act on the other in the same step, order them (an optional module dependency puts FEMFX first) and hand over the impulses in a hook that runs just before the second engine steps, not after both have stepped.

Tested:
- Node vs x86 tables in docs/WEB.md.
- Physics demo with `KHY_RENDERER=gles` looks like the Vulkan run.
- The web export draws the bodies with shadows in headless Chromium.
- Breaking yard: the crate knock goes from 0.88 to 0.92 m.
- Desktop suite: 2167 pass.

From the thread lesson file lessons/femfx-in-the-browser.md.
