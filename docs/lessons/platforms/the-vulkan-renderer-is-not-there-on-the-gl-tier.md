---
id: platforms/the-vulkan-renderer-is-not-there-on-the-gl-tier
title: Game code asks the Application, not the Vulkan renderer
area: platforms
kind: fix
status: merged
date: 2026-11-30
tasks: [rule]
tags: [web, gl-tier, renderer, retire, framesize, crash, lights]
what: "Climb Race and Party died at start in a browser ('indirect call to null'): their lineups read app.renderer().size(), and the GL tier has no Vulkan renderer. Letting more modules draw there (drawsOnGlTier) is what woke the calls."
why: "app.renderer() is a null pointer on the GL tier."
how: "Games use app.retire() and app.frameSize(); GPU timings and settings behind app.glTier(). After adding drawsOnGlTier to a module, start its demo in a browser and walk into every scene. The same tier draws 16 lights: LightingBlock's foldManyLights picks the nearest."
purpose: "Any module that should also run in a browser or on a phone without Vulkan."
source: web demo test, 2026-11-30
---

## The lesson

`grep -rn 'renderer()' games demos` finds the calls; each needs the Application's own call or a `glTier()` guard.
