---
title: "19-20 October: a renderer you can swap"
date: 2026-10-20
description: "The graphics backend became a part like any other, so OpenGL can sit beside Vulkan."
---
The engine's parts now draw through one interface of our own (we call it the RHI): buffers, textures, pipelines and
commands in the engine's words, with Vulkan behind them. It is the groundwork for the OpenGL path that old PCs,
browsers and phones need.

- **[proven]** The engine's modules were moved over one at a time, each step checked by the test suite.

**Credits:** SPIRV-Cross (Khronos) translates the shaders for OpenGL.
