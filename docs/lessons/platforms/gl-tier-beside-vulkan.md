---
id: platforms/gl-tier-beside-vulkan
title: Putting an OpenGL / GLES tier beside a Vulkan engine
area: platforms
kind: technique
status: merged
date: 2026-11-01
tasks: [P4]
tags: [opengl, gles, vulkan, renderer]
what: An OpenGL/GLES renderer tier next to the Vulkan one.
why: Old and small devices need GL.
how: "See the body: keep Vulkan's picture layout and flip once, translate shaders with SPIRV-Cross."
source: thread lesson file lessons/gl-tier-beside-vulkan.md
---

## The lesson as written by its thread

### 1. Keep Vulkan's picture layout and flip only once
- Store every offscreen target with row 0 at the top, the same as Vulkan. Then projections, read-backs and screenshots stay the same on both backends.
- Turn the picture upright in one place only: the blit to the window (`GlDevice::presentToWindow`).
- If you draw straight into the window (framebuffer 0) with a Vulkan-style projection, the picture comes out upside down. Draw into a target first, as Lua's 2D layer does (`Module::renderOverDisplay`, before `present`). Draw into the window only with renderers that use GL's own conventions (the RmlUi GL3 and ImGui GL3 backends).

### 2. sRGB: encode exactly once
- The tone map writes sRGB-encoded colour into an RGBA8 target.
- When you copy that target to a window, the copy is still encoded a second time if two things are true: the window is sRGB-capable, and `GL_FRAMEBUFFER_SRGB` is on. The picture comes out washed out. Llvmpipe's EGL windows are sRGB-capable.
- Fix: turn `GL_FRAMEBUFFER_SRGB` off around the blit on desktop GL. GLES has no such switch.
- How it hid: the screenshots were read from the target before the blit, so they looked fine. Read screenshots back from the window (`readWindow`) so tests see what the player sees.
- UI drawn over encoded colour also blends in encoded space. Vulkan does the same on a 10-bit (UNORM) swapchain, and blends in linear light on an 8-bit sRGB swapchain. On GL, translucent panels are a little darker. That is acceptable: GLES and WebGL don't promise an sRGB-capable window.

### 3. One shader source, a `.gl` variant
- Compile each lit shader twice: once as is, and once with `-DKHY_GL_TIER` into `x.gl.frag.spv`. SPIRV-Cross turns the variant into GLSL / GLSL ES when the pipeline is made.
- Under `KHY_GL_TIER`, leave out storage buffers and compute-made images, because GLES 3.0 has neither. Use `tierShader(glTier, path)` to pick the variant. A vertex shader that includes the lighting block needs a variant too.
- When a shader reads a float array from a storage buffer (2D shadow distances, 64 x 512 floats), store it on GL as an RGBA16F image instead: 4 floats per texel, one row per light. Read it with `texelFetch(img, ivec2(bin / 4, row), 0)[bin % 4]`. Upload it with `glTexSubImage2D` (`GlDevice::updateTexture`).

### 4. Move modules over one at a time, and say which ones aren't
- Add `Module::drawsOnGlTier()` as an opt-in. Modules that don't opt in are kept but never started, and the log names them. The game starts on GL from day one, and each part adds modules.
- Look for `app.device()`, `app.renderer()` and `vulkanGpu()` in each module, and route them through `app.gpu()` (rhi::Device) or `app.retire()`.
- An unconverted path tends to show up only under particular conditions. For example, LOD index buffers are made only when a model is small on screen. Once the player module brought a third-person camera, that path crashed with a null `VulkanGpuDevice`. Test with a real game camera, not only a close-up test scene.
- On GL, the "GPU-only" paths become the CPU paths the engine already had: CPU skinning, CPU particles (`KHY_PARTICLES_CPU`), and cloth pairs on the CPU. Turn them on automatically in the tier rather than adding new ones.

### 5. Use the libraries' own GL renderers for the UI
- RmlUi and Dear ImGui ship GL3 renderers (MIT). Vendor RmlUi's in `external/` and change three things:
  1. Let it pick GL or GLES at run time: the `#version` line, the precision lines, and no border colour on ES.
  2. Load it through the engine's GL loader.
  3. Override `LoadTexture`. The stock renderer reads only TGA files, and the game's PNGs go through the cooked-art reader.

### 6. Comparing pictures
- Compare GL with Vulkan using the mean difference and the share of pixels off by more than 8. On the Radeon, the real scenes land at 0.05 to 0.3 / 255.
- Cloud warning: lavapipe's Vulkan drew no character shadows, while GL on llvmpipe did. Check a difference that looks wrong on real hardware before chasing it.
- Every Vulkan change in this work was checked against the previous build's picture with a max difference of 0. To make the base pictures, stash, build and shoot, then pop.

Tested: in the cloud, the suite gave 2094 pass, plus 1 known cloud-only fail. On soucouyant's 9070 XT, it gave 2103 pass and 0 VUIDs. GL and GLES were within 0.05 to 0.3 / 255 of Vulkan on the compare, menu, valley, cave, lake and terrain scenes.

From the thread lesson file lessons/gl-tier-beside-vulkan.md.
