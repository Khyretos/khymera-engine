---
title: "3-9 September: a cube, a grid and 20,000 particles"
date: 2026-09-09
description: "The first commit of what is now Khymera Engine, and the first week."
---
The first commit is small on purpose: a window with a Vulkan swapchain, a **module system** that everything else
plugs into, a spinning cube, a reference grid, 20,000 particles simulated on the GPU and a performance overlay.
The rule from day one: a game is a list of modules.

By the end of the week there were soft bodies from AMD's FEMFX, a game-menu demo in HTML and CSS, lighting with
shadows and a first destruction module.

- **[proven]** The first version built and ran on a software Vulkan device with no screen, checked with screenshots.

The code is written by an AI (Claude, by Anthropic) working directly in the repository, directed by the engine's
author. Read it like any codebase you didn't write yourself.

**Built on:** SDL3, Vulkan, Dear ImGui, AMD FEMFX, RmlUi.
