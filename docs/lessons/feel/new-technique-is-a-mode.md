---
id: feel/new-technique-is-a-mode
title: A new technique is added as a mode, the old one stays
area: feel
kind: direction
status: standing
date: 2026-11-12
tasks: [rule, PF10]
tags: [modes, research rule, default, options, antialiasing, dithering]
what: Never replace a working feature with a new technique unless the gain is clearly noticeable. Add it as another mode the game picks (and the player can lower). A technique becomes the default only if it is better in both looks and performance.
why: khymera-engine serves many games with different budgets; robustness means several techniques side by side.
how: "Research rule: default if better in performance AND looks, an option if better in one, skip if neither. Keep the old path and its tests."
purpose: Pick the mode that suits the game; the engine keeps the others working.
kees: offer the robustness of applying different techniques
source: Kees 2026-11-01 (flat vs volumetric clouds), 2026-11-12 21:03 (all rendering and AA techniques welcome as options)
related: [feel/no-dither-by-default, feel/every-effect-is-tunable]
---

## Examples

- Flat clouds and volumetric clouds are both modes of the living sky.
- Dithered, noisy and temporal techniques (cheaper AA, stippled transparency, checkerboard,
  the grainy CORTAO AO variant) are welcome as options, never the default unless better in both
  looks and speed (Kees 2026-11-12 21:03: "implement them all but just not as a standard unless
  they are visually and performance wise better").
