# FidelityFX SDK (FSR 3.1 upscaler) in kke

From https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK at tag
v1.1.4, commit c6efa6bf7f2027b3ec94f28578bb5965eabb9e55 (2025-05-08), MIT
(LICENSE.txt).

Kept, under `sdk/`: the FSR 3.1 upscaler (`src/components/fsr3upscaler`),
its GLSL passes (`src/backends/vk/shaders/fsr3upscaler`), the SDK's Vulkan
backend (`src/backends/vk/ffx_vk.cpp`), the shared code it needs
(`src/shared`, `src/backends/shared` with only the upscaler's blob
accessor), the host headers it includes and the GPU headers its shaders
include (core, fsr3upscaler, spd, fsr1). Frame generation (ENG-F14, added
2026-11-01 from the same tag, with Kees's OK): the frame interpolation and
optical flow components (`src/components/frameinterpolation`,
`src/components/opticalflow`), their GLSL passes
(`src/backends/vk/shaders/frameinterpolation`, `.../opticalflow`), their
GPU headers and host headers. Left out: every other effect, the SDK's
frame generation swapchain (`FrameInterpolationSwapchainVK`, Win32 threads
and handles: kke presents the generated frame itself), DX12, the samples,
the docs and
FidelityFX_SC (a Windows-only shader compiler): kke builds the permutation
headers with glslang (`tools/fsr3/gen_permutations.py`).

Changes to AMD's files, each marked `kke:`:

- `ffx_fsr3upscaler.h`, `ffx_frameinterpolation.h`, `ffx_opticalflow.h`:
  the context is twice the SDK default size.
  `wchar_t` is 4 bytes on Linux, so the private context (full of wide
  resource names) doesn't fit the Windows-sized one.
- `ffx_vk.cpp`, `findMemoryTypeIndex`: falls back to a device-local type
  that is also host-visible when there is no other (integrated GPUs,
  software Vulkan, some resizable-BAR setups), as in FSR 2.
- `ffx_vk.cpp`: `vkGetBufferMemoryRequirements2` by its core name when the
  KHR name isn't loaded (the app didn't enable the old extension).
- `ffx_vk.cpp`: the scratch arrays are aligned to `max_align_t`, not 4
  bytes (GCC's vector stores crashed on the misaligned structs).
- `ffx_vk.cpp`: barriers on a depth+stencil image cover both aspects.
- `ffx_vk.cpp`: no frame generation hook (its swapchain is left out).
- `ffx_fsr3upscaler_callbacks_glsl.h`: the luma history is declared
  `rgba16f`, the format the upscaler creates it in (the SDK said `rgba8`; the
  validation layer reported the mismatch, whose stores are undefined).
- `ffx_frameinterpolation_optical_flow_vector_field.h`: two reads of the
  optical flow confidence into an unused value removed (the SDK never binds
  that image; the validation layer reported the unbound read).
- `ffx_vk.cpp`: the descriptor pool gets all six of its sizes (the SDK
  passed 5, leaving out storage buffers, which frame generation binds).

Ours: `src/backends/shared/blob_accessors/ffx_frameinterpolation_shaderblobs.*`
and `ffx_opticalflow_shaderblobs.*` (the SDK's own accessors for these two
were not fetched; ours follow the upscaler's, over the headers
tools/fsr3/gen_permutations.py writes), `kke_compat.h` (force-included: the MSVC names AMD's sources use,
volk, `<cmath>`) and `kke_names.h` (renames the SDK backend's functions
that FSR 2's backend also defines, so both link into one engine).

Known, upstream: FSR 2's Vulkan backend (external/fidelityfx-fsr2) also
leaves depth-only barriers on depth+stencil images and binds one image
both as sampled and storage in a pass; the validation layer reports both.
FSR 3.1 runs clean.
