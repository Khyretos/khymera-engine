---
id: effects/volumetric-clouds-as-a-second-mode
title: Volumetric clouds as a second mode; probes dim under cloud shadows
area: effects
kind: technique
status: merged
date: 2026-11-01
tasks: [earlier]
tags: [clouds, volumetric, probes, modes]
what: Volumetric clouds added next to the flat ones, with light probes dimming under cloud shadows.
why: Keep features, add modes.
how: See the body.
source: thread lesson file lessons/volumetric-clouds-and-probe-sun-share.md
---

## The lesson as written by its thread

Tested 2026-11-01 in khymera-engine (claude/living-sky 92655354): 2072 tests pass, zero warnings.

### 1. Add a technique, keep the old one
Kees's rule: never replace a feature unless the gain is clearly noticeable. The flat cloud layer stays the default;
volumetric clouds are a second mode chosen by a game number (`sky.cloudVolume 0..1`), times a player slider
(`graphics.cloudVolume`, 0 = flat). In the shader, one uniform (`cloudLayer.w`) picks the path:

    bool volume = lighting.cloudLayer.w > 0.0;
    vec2 cloud = volume ? vec2(0.0) : cloudAt(dir, at, relief);       // old flat layer
    vec4 heaps = volume ? cloudVolume(dir, lighting.cloudLayer.w) : vec4(0, 0, 0, 1);

### 2. Measure noise before you remap it
Schneider's Perlin-Worley "base" came out between 0.68 and 0.93 (5th..95th percentile). Remapping by coverage
straight away covered the whole sky at 40 % cover. A 20-line C++ program printed the percentiles, and one line fixed it:

    base = clamp((base - 0.68) / 0.25, 0.0, 1.0);   // spread to 0..1, then coverage means what it says

The same program estimated how much ground is shadowed (56 % at 40 % cover, too much), which led to the
average-erosion bias on coarse samples (37 %). Check numbers offline before you burn 5-minute render runs.

### 3. Stable ray-sphere for a planet-sized shell
With the camera on a sphere of radius R = 6 360 km, `-b + sqrt(b*b + c)` loses everything in float when looking up.
Use the product of the roots instead:

    float b = R * dy, c = h * (2R + h), s = sqrt(b*b + c);
    t = b >= 0 ? c / (b + s) : s - b;

### 4. Split light by where it came from
For bounce light to dim under a cloud, each probe stores its "sun share": sun light on hits (plus the share carried
through earlier bounces) divided by its total, both as luminance of the constant SH term. The shader then does

    probe *= mix(1.0, cloudShadowAt(worldPos), sunShare);

New file data goes *after* the old data, so older readers stop before it and old files load with share 0.

Quick check: `natural_light.lua` (docs/cookbook/recipes) shows sky light, probes, hardware rays and software rays by sun, then by moon.

From the thread lesson file lessons/volumetric-clouds-and-probe-sun-share.md.
