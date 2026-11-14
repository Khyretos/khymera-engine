---
id: lighting/count-lights-per-pixel
title: Count lights listed against lights reaching per pixel
area: lighting
kind: fix
status: merged
date: 2026-11-13
tasks: [133e]
tags: [clustered lighting, cluster grid, culling, many lights, night, gpu]
what: "The night town cost 2.65 ms of GPU for its lights: from above, a ground pixel walked about 24 lamps to be lit by one."
why: Hundreds of lamps are needed for a lively night town; the cost must come from lights that reach, not lights listed.
how: "kke::ClusterGrid 32x18x32 (later 24x14x32 from 4 m), first slice from the eye to 5 m, a tile side-plane test, and lamps out of view culled on the CPU: about 6 listed from above, 2 on the street, none missed."
purpose: A game with many lights checks the listed-to-reaching ratio before tuning shaders.
source: 133d PC run 2026-11-13
settings:
  - name: KKE_CLUSTER_GRID
    default: 24x14x32@4
    range: XxYxZ@first-slice-m
    does: the cluster grid (lights and decals share it)
  - name: KKE_TOWN_LAMP_GLOW ('Lamp glow' slider)
    does: the lamp lens glow, now (1.9,1.3,0.62)
proof: [showcase/3d-gameplay/task133e/]
related: [lighting/lamps-fade-with-distance, lighting/shop-lights-cast-shadows]
---

## Lesson (tested)

The cost was not in the lights but in how many each pixel had to look at: a probe that counted listed
against reaching lamps per pixel on the real town layout showed 24 to 1 from above, which no amount of
shader tuning would have fixed. Gotcha: the tile planes' Y sign must follow Vulkan's flipped projection;
the probe's "missed" column caught it at once.

## Also found

Stepped rings in a capture were an 8-bit capture of a 10-bit screen: KKE_SHOTS to .ppm writes 16-bit from
a 10-bit swapchain and ffmpeg yuv420p10le keeps it (docs/TEST_HARNESS.md).
