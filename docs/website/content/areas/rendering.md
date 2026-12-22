---
title: Rendering
description: Vulkan from the ground up, with an OpenGL ES path for older and smaller machines. Light, sky, water and upscaling.
weight: 10
---
**What works in 0.1.0**

- A Vulkan 1.3 renderer, with physically based materials, soft shadows and hundreds of clustered lights (a whole town lit at night).
- Sky, volumetric clouds, moods and a day and night cycle, ground mist, water with waves and foam, and generated terrain.
- 62 ready-made particle effects (fire, smoke, sparks and more) on the graphics card, instanced models, and occlusion culling that skips what the camera can't see.
- Anti-aliasing (SMAA, TAA) and upscaling with AMD FSR 3.1, so a game can draw fewer pixels and still look sharp.
- An OpenGL ES path for machines without a good Vulkan driver, and a fallback that draws on the processor when there is no graphics card at all.
- Quality presets from Low to Ultra, and phone and handheld profiles that pick sensible settings on their own.

<div class="gallery">

{{< shot src="media/alpha/203-campfire-49e3e11e1.webp" video="media/alpha/203-campfire-49e3e11e1.mp4" caption="A campfire with embers and smoke, from the particle library." >}}

{{< shot src="media/alpha/G356-15ad44dee-trailer.webp" video="media/alpha/G356-15ad44dee-trailer.mp4" caption="Trailer mode: a clean camera flight over the hills and sky." >}}

{{< shot src="media/alpha/G875-5f6dd2289-56-trees.webp" caption="56 different low-poly trees from the engine's tree generator." >}}

{{< shot src="media/alpha/G911-5f6dd2289-after-GL-vs-Vulkan.webp" caption="Volumetric clouds on the OpenGL tier next to Vulkan." >}}

</div>

**Try it:** the showcase (`khy_demo`), the walking tour and the worlds demo. Read more on [Vulkan from the ground up](/features/rendering/) and in the manual's [rendering principles](/docs/RENDERING_PRINCIPLES.html).

**Still rough**

- Some effects are early: the lake water on phones still shows a regular pattern, and particle effects are still being tuned.
- The OpenGL path leaves out some desktop features, the editor among them.
- Ray-traced reflections and shadows are optional and need a graphics card with ray queries; bounced light is screen-space or from light probes.
- Direct3D 12 and virtual geometry are not there yet. Both are on the [roadmap](/roadmap/).
