---
id: lighting/window-glass-is-a-thin-pane
title: Window glass is a thin pane, clear from both sides with the sky reflected, not a body
area: lighting
kind: fix
status: merged
date: 2026-11-16
tasks: [156k]
tags: [glass, windows, translucent, refraction, fresnel, reflection, procedural city, shaders]
what: "PC run 2026-11-15 21:20 (156j): the town's glass looked frosted and milky from outside up close, clear from inside (showcase/3d-gameplay/task156j/inside-walk.mp4, first seconds)."
why: "drawTranslucent shades a body (jelly, water, a glass block): its path is 1 m / cos(view angle), it scatters light in, glows with light from behind, and refraction bends the view as if the body went 1 m deep. A pane seen at a glancing angle up close became an 8 m jelly, lit by the sun on the street side (milky) and dark on the room side (clear)."
how: "DynamicMeshRenderer::drawGlass (khy/SphereImpostors.h) draws the same two passes with a negative metallic, which translucent.glsl reads as a thin pane (translucentThin): what passes is the tint over the ray's refracted path inside the pane (at most 1.34 x, n = 1.5) times both faces' Fresnel loss (thinPaneTransmittance), nothing is scattered, nothing glows through, nothing bends (ior 1), and the light added is 2 x Fresnel x the prefiltered sky along the reflection (skyReflection) plus the sun's highlight. CPU copies khy::thinPaneTransmittance and khy::bodyTransmittance (Refraction.h), tests/test_refraction.cpp. The crowd demo's town glass uses it (CrowdDemoModule::renderTranslucent); KHY_TOWN_GLASS_THIN=0 draws the old body for an A/B."
purpose: "Any window, shop front, car window or glass door: a pane is two faces, not a volume. Keep drawTranslucent for jelly, water and solid glass blocks."
source: "Coordinator's 156k brief from the 156j PC run (2026-11-15 21:20), walk frame task156k-ev-walk-01.png"
settings:
  - name: KHY_TOWN_GLASS_THIN
    default: "1 (thin panes)"
    range: "0 or 1"
    does: "0 draws the town glass as the old 1 m body, for a before/after"
  - name: glass roughness
    default: "0.04"
    range: "0.0 - 0.3"
    does: "how sharp the sky's reflection and the sun's highlight are"
proof: [showcase/3d-gameplay/task156k/]
related: [world/glass-is-drawn-see-through]
---

## What happened

Seen from the street a metre or two from an office lobby, its glass read as frosted white; from inside
the same glass was clear.

## The fix

`engine/shaders/translucent.glsl` gained `translucentThin` and `thinPaneTransmittance`;
`translucent_absorb.frag`, `translucent_light.frag` and `translucent_refract.glsl` take the thin branch when
the push's metallic is negative. `DynamicMeshRenderer::drawGlass` passes it.

## How to check it

`KHY_CROWD_VIEW=free` close to an office lobby's glass (TEST-156k.md job 3, glass-close.png against
glass-close-body.png with `KHY_TOWN_GLASS_THIN=0`): clear from outside, the sky and street faintly
mirrored at a glancing look, no white veil.

## Lesson

Choose the optical model by the object's shape: a pane's thickness is millimetres whatever the view
angle. A "volume" model on a thin sheet gets milky exactly where the camera is closest.
