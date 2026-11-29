---
title: "17-18 October: rays and a cleaner picture"
date: 2026-10-18
description: "Ray-traced shadows and reflections, plus anti-aliasing, bloom, depth of field and decals."
---
- **Screen-space global illumination** and, where the hardware allows, **ray tracing** inside the shaders.
- **Reflections** in two modes: a lighter one of our own and classic full tracing, so they can be compared.
- **A cleaner picture:** better anti-aliasing, bloom, depth of field and decals.
- **Tens of thousands of raindrops, snowflakes and sparks** on the GPU.

![Goblin horde with effects](/media/goblin-horde.webp)

- **[theory]** The best mode depends on the machine; no frame rates are quoted here.

**Credits:** Vulkan ray queries, tinybvh for software rays (Jacco Bikker).
