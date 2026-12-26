---
id: platforms/vr-eyes-off-screen-and-layers
title: VR eyes off-screen, HUD as a layer, passthrough by alpha
area: platforms
kind: technique
status: merged
date: 2026-11-01
tasks: [F20]
tags: [vr, openxr, hud, passthrough]
what: VR eyes rendered into images at the headset's size, the HUD as its own layer.
why: Sharp eyes and a readable HUD.
how: See the body.
source: thread lesson file lessons/xr-offscreen-eyes-and-layers.md
---

## The lesson as written by its thread

1. Render VR eyes into your own image at the headset's size, not the window's. Make the framebuffer with the window's render pass so every existing pipeline stays compatible. Then draw the window as a mirror of that image.
2. Draw the UI into a separate transparent image (clear 0,0,0,0). Show it in the headset as an OpenXR quad layer with XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT, and leave the UNPREMULTIPLIED bit off, since UI blending gives premultiplied output. Text stays sharp.
3. A HUD panel that stays put while the player glances around and follows a turn of more than about 35 degrees, using std::remainder for the short way round, is easy to unit test as a pure function.
4. Check the runtime before you use hand tracking: the extension can be offered while supportsHandTracking is false. Monado's simulated devices are like that, so log the reason and go on.
5. Passthrough: use ALPHA_BLEND, or ADDITIVE on see-through glasses. The scene's alpha can be taken by other effects (here it was an SSR mark), so key on black scene light instead, after skipping the sky and clearing to black. Write premultiplied output.
6. Testing headless: read the swapchain images back to the host and log their mean colour and alpha coverage (51% opaque = the sky is see-through).

From the thread lesson file lessons/xr-offscreen-eyes-and-layers.md.
