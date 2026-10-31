# FidelityFX Super Resolution 2.2 in kke

From https://github.com/GPUOpen-Effects/FidelityFX-FSR2 at commit
1680d1edd5c034f88ebbbb793d8b88f8842cf804 (2023-05-31), MIT (LICENSE.txt).

Kept: `src/ffx-fsr2-api` (the API, its shaders, the Vulkan backend). Left
out: the DX12 backend, the samples, the documentation and
`tools/sc/FidelityFX_SC.exe` (a Windows-only shader compiler): kke builds
the shader permutation headers with glslang instead
(`tools/fsr2/gen_permutations.py`).

One change to AMD's files, marked `kke:`: `findMemoryTypeIndex` in
`vk/ffx_fsr2_vk.cpp` falls back to a device-local type that is also
host-visible when there is no other (integrated GPUs, software Vulkan,
some resizable-BAR setups failed context creation without it). `kke_compat.h` (ours, force-included) supplies
`_countof`, `wcscpy_s` and volk for building with GCC and Clang.
