---
id: effects/fire-is-tongues-not-dots
title: Fire is a few soft tongues with a hot core, not many dots
area: effects
kind: fix
status: merged
date: 2026-11-15
tasks: [203]
tags: [fire, flame, torch, campfire, particles, glow, noise, heat haze, refraction, additive, look]
what: "Kees: the fire looks like dots. The built-in fire, campfire and torch were 30 to 40 small round glows a second, each fading yellow to red on its own, so up close every one read as a separate dot."
why: Fire is in every torch, brazier, campfire and burning wreck; if it reads as dots the whole scene reads as a placeholder.
how: "Glow layers got flame (1 to 8: height / width). Such a glow is drawn as a tongue: a card standing up toward the camera, its base under the particle, shaded by effect_flame.glsl: two octaves of value noise rising through it tear the outline more toward the tip; what is left is a temperature, white-yellow at the core, orange to deep red at the rim, soft to nothing at the edge, added as light. Fires are now 16 to 22 large tongues a second plus 10 short round ones at the base (the steady body). Over each tongue a heat-haze card (effect_haze.frag) shows the scene behind a few pixels off along the same noise; the scene copy is kke::BehindPass, which Application now makes for the haze alone (wantSceneBehind) without turning refraction on."
purpose: "Any fire, torch, candle, burner or magic flame: a few large soft additive shapes with a hot core and cooler edges, moving inside themselves, read as fire; many small uniform sprites read as dots, however many there are."
source: "Kees in the project chat, 2026-11-15 (task 203)"
settings:
  - name: flame (particle layer)
    default: 0
    range: 0, or 1 to 8
    does: glows only; above 0 each is a tongue of flame that many times as tall as wide (CPU layers only)
  - name: FlameLook noise (fx.flames)
    default: 0.65
    range: 0 to 1
    does: how torn and flickery the outline is (0 smooth teardrops)
  - name: FlameLook core
    default: 0.75
    range: 0 to 1
    does: how white-hot the core is
  - name: FlameLook edge
    default: 0.7
    range: 0 to 1
    does: how deep red the edges go
  - name: FlameLook flicker
    default: 1
    range: 0 to 8
    does: x how fast the noise rises through the flame
  - name: FlameLook haze
    default: 0.6
    range: 0 to 1
    does: heat-haze strength; 0 draws none (one card less per flame)
  - name: FlameLook hazeSize
    default: 1.6
    range: 1 to 4
    does: x the flame, how far the haze reaches
  - name: graphics.heatHaze (player setting "Heat haze")
    default: 1
    range: 0 to 1
    does: scales every flame's haze (0 = none)
  - name: KKE_PARTICLES_FLAMES
    range: round
    does: the particles demo draws the same flame layers as round glows (shape only; the old effects were also brighter)
  - name: KKE_PARTICLES_CLOSE
    default: 0
    range: 0 or 1
    does: the particles demo starts 1.5 m from the stone (a close look at one flame)
proof: [showcase/3d-gameplay/task203/]
related: [effects/carried-flames-follow-their-torch, effects/held-flames-burn-in-the-basket, effects/see-through-surfaces-and-screen-passes]
---

## What happened

The `torch` effect emitted 35 glows a second (radius 6 to 10 cm, life 0.3 to 0.5 s), the `campfire` 30,
the `fire` 40. Each glow is a round soft disc. Seen from more than a metre they blur into a glow; close up,
as in the dungeon with a torch in the hand, every disc is visible on its own: dots, with no shape between
them and no hot middle (each disc fades yellow to red by its own age, so the reds are dots too).

## The fix

- `Particle::flame` / layer `flame`: the glow's quad becomes a card standing up along world up as the
  camera sees it, `flame` times as tall as wide, its base 0.8 radius under the particle
  (`engine/shaders/effect_quad.glsl`). The flame's look rides in the instance's unused streak and extra.
- `engine/shaders/effect_flame.glsl`: a teardrop (round base, widest a fifth up, a point at the tip)
  whose x is pushed by two octaves of rising value noise, more toward the tip, and which the noise eats
  into in its upper half, so tongues break apart. The remaining "heat" picks the colour: the core goes
  toward white-yellow (`core`), the rim toward deep red (`edge`), the body fades softly (no outline).
- Data: `fire`, `campfire` and `torch` now have one layer of rising tongues (flame 1.8 to 1.9) and one of
  short low tongues at the base (flame 1.4 to 1.5, `follow: 1` on the torch). Colours went from 5-6 down to
  about 0.6-0.9 and more saturated (red 0.8, green 0.3, blue 0.05): a dozen large overlapping tongues add up,
  and the AgX tone map turns anything much brighter into grey-white, so the old values gave a white blob.
  The core is pushed brighter and yellower by `core` instead. The campfire keeps 3 embers a second.
- A tongue also hides 80% x its body of what is behind (glow pipeline ONE / ONE_MINUS_SRC_ALPHA; round
  glows write alpha 0, so they stay pure light): against a bright sky pure additive light washed to grey.
- Soft base: where the behind image is there, a tongue fades out within 0.6 radius of the surface behind
  it, so the fire's bottom no longer ends in a hard line on the stone or the torch head.
- Heat haze: `engine/shaders/effect_haze.frag`, drawn first, a card 1.6 x the flame lifted over it,
  alpha-blended copy of the scene behind (kke::BehindPass) shifted by noise, at most 6% of the card's
  width on screen (10 px), never pulling in something nearer than the flame. `Application::wantSceneBehind`
  makes that copy while flames are on screen even with reflections off (with the haze at 0 too: the soft base reads it); `lighting.behind.w` says it is
  there, `.x` still means refraction, so water and glass do not change when a torch comes into view. The
  wish is kept 10 s after the last flame: it keeps the scene depth readable, and switching that remakes the
  scene images (a hitch each time a torch came into view).
- Every number: `kke::ParticleEffects::FlameLook`, Lua `fx.flames{...}`, the particles demo's Flames
  panel, the player's "Heat haze" setting.

Learned from, reimplemented: GPU Gems 1 ch. 6 "Fire in the 'Vulcan' Demo" (Nguyen): few large additive
flame sprites; Inigo Quilez's value noise and domain warping articles: noise-distorted coordinates;
GPU Gems 2 ch. 19 "Generic Refraction Simulation" (Sousa): screen-space refraction by a noise offset.

## How to check it

`ParticleLibrary.TheBuiltInFiresAreTonguesOfFlame`: every glow of the three fires is a flame, two flame
layers each, a running torch has fewer than 40 particles alive. `ParticleLibrary.FlameIsCheckedAndSavedWithTheEditorsEdits`.
Look: `./kke demo particles` (campfire first), Flames panel, "Round glows instead (shape only)" compares the shape.

## Lesson

For fire, shape beats count: a few large soft tongues with a white-yellow core, red edges and noise
moving up inside them read as fire; many small uniform glows read as dots however many you add.

## Soucouyant result (2026-11-15)

Merged at aaa07198 (0 warnings, 3133 pass). The campfire shows tall torn tongues with no dots; dungeon GPU +0.07 ms. Proof: showcase/3d-gameplay/task203/ (BEFORE, AFTER, side by side). Open (203b): the wall torch is smaller and paler than before, the heat haze is not visible, and the 1% low in the dungeon hall dropped from 320 to 228 fps (CPU side).
