---
id: feel/no-dither-by-default
title: No dither or grain in the default look
area: feel
kind: direction
status: standing
date: 2026-11-12
tasks: [15b, PF10]
tags: [dithering, noise, grain, lod fade, options]
what: Kees hates dither patterns and grain. The default look stays noise-free; dithered or noisy techniques exist only as options that are off by default.
why: Dither reads as a broken picture to him; but on weak hardware a dithered option can buy real speed, so it is allowed as a choice.
how: "LOD levels switch at once by default (graphics.lodFade 0, TD-19; the switch is at about a pixel of error, so it does not show); the 4x4 Bayer cross-fade is an option (lodFade above 0); a blended fade is the planned better option; dithered modes ship as tunable options with numbers against 16.7 ms and a clip for his look."
purpose: Keep shipped defaults clean; offer cheap dithered modes in a low preset only after asking Kees.
kees: the no dithering rule is just to not Allow it to be a standard but have it as options
source: Kees 2026-11-09 01:28 and 2026-11-12 20:59
related: [feel/new-technique-is-a-mode]
---

## Notes

- Open question (not yet asked): may the auto-picked Low preset (PF9) switch a dithered option on?
  Until he answers, no preset does.
- For the mist rings (96b) dithering was explicitly "not the fix unless nothing else works"; drawing
  the layer per pixel removed them instead ([mist reacts](../effects/mist-reacts-to-actions-and-wind.md)).
- TD-19 (2026-11-23): graphics.lodFade's default went from 0.25 s of Bayer dither to 0 (hard switch). If a pop shows
  anywhere, the fix is a blended fade or a later switch distance, not the dither back.
