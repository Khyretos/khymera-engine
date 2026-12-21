# AMD FSR SDK (FSR 3.1.6 upscaler and frame generation) in khy

From https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK at tag
v2.4.0, commit 7539ae8b6568ad29ed78a753404351daf3b5cca7 (2026), MIT (the
notice at the top of every file, repeated in LICENSE.txt). Before
2026-11-12 this folder held v1.1.4 (FSR 3.1.4, commit c6efa6b).

## What SDK 2.x is, and what khy takes from it

SDK 2.x is built around FSR 4 ("FSR Redstone"), which AMD ships only as
signed Windows DLLs for DirectX 12. khy does not use it: no source, no
Vulkan, no Linux, not FOSS. What khy takes is the part that is still
published as MIT source under `Kits/FidelityFX`: the FSR 3.1.6 upscaler,
frame interpolation and optical flow, and the Vulkan backend.

That source tree is not complete in 2.4.0: it has no build files, the
generated `git_hash_branch.h` is missing, the Vulkan backend goes through a
"provider" layer (`ffx_backends.h`, `ffxProviderExternal`) whose other half
is not published, and the shaders exist as HLSL only (the GLSL passes and
`*_callbacks_glsl.h` of 1.1.4 are gone). khy fills those gaps itself, see
"Ours" below.

Kept, under `sdk/` (the SDK's own folder names below `Kits/FidelityFX`):

- `api/include`, `api/internal` (the shared C++ code and the shared GPU
  headers in `api/internal/gpu`),
- `backend/vk` (`ffx_vk.cpp`, `ffx_vk.h`),
- `upscalers/include`, `upscalers/fsr3` (the FSR 3.1.6 upscaler, its GPU
  headers, the fsr1 and spd headers it includes),
- `framegeneration/include`, `framegeneration/fsr3` (frame interpolation and
  optical flow with their GPU headers and AMD's own shader blob accessors).

Left out: FSR 4 and everything else that comes as a DLL, the denoisers and
radiance cache, DX12, the provider layer (`ffx_api.cpp`, `ffx_provider.h`,
`ffx_query_fallback.cpp`), blob compression (miniz), the SDK's frame
generation swapchain (Win32 threads and handles: khy presents the generated
frame itself), the HLSL pass files, the samples and docs, and FidelityFX_SC
(a Windows-only shader compiler): khy builds the permutation headers with
glslang (`tools/fsr3/gen_permutations.py`). Two compilers are
supported and must give the same binding tables: glslangValidator (desktop,
CI image) and glslc (the only one in the Android NDK). glslc runs without
`-O`: its optimizer strips the resource names the backend binds by. The
generator stops the build when a pass comes out with a nameless resource.

## Ours

- `sdk/glsl/`: the GLSL side AMD no longer ships. `ffx_core_glsl.h`, the
  three `*_callbacks_glsl.h` and the `.glsl` pass files started as the
  1.1.4 files (MIT, same notice) and carry the 1.1.4 to 2.4.0 changes of
  the HLSL side, ported by hand:
  - samplers sit at bindings 320 and 321 (the backend's
    `SAMPLER_BINDING_SHIFT` went from 1000 to 320),
  - frame interpolation's constant buffer: `upscalerTargetSize` became
    `colorRectSize`, new `colorRectBase` (`ColorRectBase()`,
    `ColorRectSize()`),
  - the inpainting weight no longer travels in the output picture's alpha
    but in its own R8 image (`rw_inpainting_mask`, `r_inpainting_mask`),
    bound in the interpolation pass (write), the inpainting pyramid pass
    (read) and the inpainting pass (read and write). All three need it:
    with the pyramid pass left on the old alpha, the generated picture
    gets pure white 2x2 dots at disocclusions.
    `tools/fsr3/gen_permutations.py` (`MUST_BIND`) stops the build when one
    of the three does not bind it.
  When the SDK is updated again: diff AMD's `*_callbacks_hlsl.h` and
  `internal/shaders/*.hlsl` between the two tags and carry every change
  into these files; the GPU headers both languages share come from AMD
  unchanged.
- `sdk/api/internal/ffx_backends.h` and `khy_backends.cpp`: stand in for
  the provider layer. The two functions the effects ask it for
  (`GetResourceSizeFromDescription`, `GetBackendContextGpuMemoryUsage`) go
  straight to the Vulkan backend.
- `khy/git_hash_branch.h`: the header AMD's build generates; empty.
- `khy_compat.h` (force-included: the MSVC names AMD's sources use, such as
  `__declspec`, `strncpy_s`, `_TRUNCATE`, `UNREFERENCED_PARAMETER`; volk;
  `<cmath>`) and `khy_names.h` (renames the SDK backend's functions that
  FSR 2's backend also defines, so both link into one engine).

## Changes to AMD's files, each marked `khy:`

- `ffx_fsr3upscaler.h`, `ffx_frameinterpolation.h`, `ffx_opticalflow.h`:
  the context is twice the SDK default size. `wchar_t` is 4 bytes on
  Linux, so the private context (full of wide resource names) doesn't fit
  the Windows-sized one.
- `ffx_vk.cpp`, `findMemoryTypeIndex`: falls back to a device-local type
  that is also host-visible when there is no other (integrated GPUs,
  software Vulkan, some resizable-BAR setups), as in FSR 2.
- `ffx_vk.cpp`: `vkGetBufferMemoryRequirements2` by its core name when the
  KHR name isn't loaded (the app didn't enable the old extension).
- `ffx_vk.cpp`: the scratch arrays are aligned to `max_align_t`, not 4
  bytes (GCC's vector stores crashed on the misaligned structs).
- `ffx_vk.cpp`: barriers on a depth+stencil image cover both aspects.
- `ffx_vk.h`, `ffx_vk.cpp`: the descriptor pool is sized for what the
  passes bind: `KHY_FFX_POOL_PASSES` (16) passes a context, each with
  `KHY_FFX_POOL_PER_PASS` (16) descriptors of one kind, instead of 200
  passes of 512. AMD's sizes asked for 24.6 million descriptors for one
  upscaler context, and a phone driver held 2.1 GB of memory for them
  (G459; desktop drivers don't show it). `tools/fsr3/gen_permutations.py`
  stops the build when a pass binds more than 16 of one kind, and
  `engine/src/backends/render/vulkan/Fsr3*.cpp` check the pass counts.
- `ffx_vk.cpp`: shader blobs are used as they are (khy's are not
  compressed, so miniz is not needed).
- `ffx_fsr3upscaler_callbacks_glsl.h`: the luma history is declared
  `rgba16f`, the format the upscaler creates it in.
- `ffx_frameinterpolation_optical_flow_vector_field.h`: two reads of the
  optical flow confidence into an unused value removed (the SDK never binds
  that image; the validation layer reported the unbound read).

Dropped since 1.1.4, because AMD fixed them: the descriptor pool's six
sizes (the types; the amounts are ours again, above); the frame generation hook in `ffx_vk.cpp` is now behind
`FFX_FRAMEGENERATION`, which khy leaves undefined.

## One thing the engine does differently for 2.4.0

The backend marks a resource it has never seen "undefined" the first time
`fpGetResource` hands it out. Frame generation gives the optical flow
result to two effects in one frame, so engine/src/Fsr3FrameGen.cpp asks for
those two resources again after the optical flow dispatch. Without that the
first frame records two layout changes for one image in one batch
(validation error VUID-VkImageMemoryBarrier-oldLayout-01197).

Known, upstream: FSR 2's Vulkan backend (external/fidelityfx-fsr2) also
leaves depth-only barriers on depth+stencil images and binds one image
both as sampled and storage in a pass; the validation layer reports both.
FSR 3.1 runs clean.
