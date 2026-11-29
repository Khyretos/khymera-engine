---
id: platforms/the-gl-tier-has-no-vulkan-device
title: The OpenGL tier has no Vulkan device, so shared code asks gpu()
area: platforms
kind: fix
status: merged
date: 2026-11-29
tasks: [158]
tags: [opengl, gl tier, windows, textures, crash, breakable, decals]
what: "On Windows, where OpenGL is picked automatically on older GPUs, a game with textured breakable walls crashed as it started."
why: "Application::textureSet made its bind group with the Vulkan device, which is null on the OpenGL tier."
how: "Code that runs on both tiers uses gpu() and Texture::ref(). The GL tier clears its texture caches before the context goes. Run every new drawing feature once with KHY_RENDERER=gl."
purpose: Any engine function a module can call on either renderer.
settings: []
proof: []
---

## What happened

The first Windows run of the textured walls crashed in
`ScriptBreakables::textureSlot`, `Application::textureSet`,
`createBindGroup`. Linux tests all ran on Vulkan, so none of them saw it.

## The fix

`engine/src/backends/render/vulkan/ApplicationVulkan.cpp` (`textureSet`),
`engine/src/Application.cpp` (`stopGlTier`).

## Again with decals (2026-11-29)

The Kreative Destruction release crashed at start on an OpenGL PC:
`site_life.lua` placed its mud patches with `decal.place`, and
`Application::placeDecal` made its textures from `m_renderer`, which is
null on the OpenGL tier (found with `addr2line` on the crash offset from
the Windows event log). Every `Application` setter that reaches
`m_renderer` now checks it (decals say they need Vulkan and return nil to
the script).
