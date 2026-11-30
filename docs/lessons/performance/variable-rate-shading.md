---
id: performance/variable-rate-shading
title: Variable-rate shading with a shading-rate image
area: performance
kind: technique
status: merged
date: 2026-11-01
tasks: [F06, 148d]
tags: [vrs, vulkan, shading rate]
what: VK_KHR_fragment_shading_rate runs the fragment shader once per 2x2 or 4x4 pixels in chosen tiles.
why: Cheaper shading where detail is not seen.
how: See the body.
source: thread lesson file lessons/variable-rate-shading-attachment.md
---

## The lesson as written by its thread

**What:** VK_KHR_fragment_shading_rate lets the fragment shader run once per 2x2 or 4x4 pixels in chosen tiles.
Depth and coverage stay per pixel, so edges stay sharp; only shading is shared.

**Steps that worked (khymera-engine ENG-F06):**
1. Device: check the extension, `attachmentFragmentShadingRate` + `pipelineFragmentShadingRate`, R8_UINT with
   FRAGMENT_SHADING_RATE_ATTACHMENT and STORAGE_IMAGE features, a texel size (8x8 on AMD). Enable the features struct in the chain.
2. Render pass: only `vkCreateRenderPass2` can attach the image (`VkFragmentShadingRateAttachmentInfoKHR` on the subpass).
   Render pass compatibility counts that attachment: every pass whose pipelines are shared must have it, and every
   framebuffer for them needs an image (a flat all-zero one for offscreen passes).
3. Pipelines: without `VkPipelineFragmentShadingRateStateCreateInfoKHR` the combiners are KEEP and the image is ignored.
   Chain it once in the one place pipelines are created: fragment size 1x1, combinerOps {KEEP, REPLACE}. In a pass with no
   image the rate stays 1x1, so chaining it everywhere is safe.
4. Each frame, outside the pass: a compute shader writes the image (GENERAL), then a barrier to
   FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL with dst stage FRAGMENT_SHADING_RATE_ATTACHMENT. Encoding: log2(w) << 2 | log2(h).
5. Unsupported rates are clamped by the GPU itself; sample shading and depth-writing shaders fall back to 1x1 automatically.

**Test without the GPU feature:** keep the rules as plain C++ functions (unit tests), and run the compute shader alone on a
software Vulkan (lavapipe) against those functions tile by tile. Only the attachment itself needs real hardware.

**Pitfall found:** a new .comp file must also be added to the shader list in CMake, or the build passes and the game
crashes at start when it loads the .spv.

From the thread lesson file lessons/variable-rate-shading-attachment.md.

## Default (task 148d, Kees 2026-11-15)

Adaptive VRS is on by default (`Renderer`'s game request: adaptive, strength 0.5). On the night street it took
2.7-3.4 ms off the GPU; Kees compared stills and said "vrs can stay on as a default, I barely see the
difference, and users/programmers can choose any other option anyways". A game sets another mode with
`render.shadingRate{mode = "off"}`; a player with Settings > graphics.shadingRate; a run with `KHY_VRS_MODE`.

## Blended and see-through draws stay full rate (G148, 2026-11-28)

Blocks on a friend's AMD Windows PC went away with VRS off: every blended or
stencil pipeline took the coarse rate. `rhi::needsFullRate` now keeps them at
1x1 (performance/vrs-leaves-blended-and-see-through-draws-alone).
