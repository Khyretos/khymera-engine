---
id: lighting/dark-mist-has-no-light-of-its-own
title: "Mist in a dark place has no light of its own: it hides, and lamps light only what is near"
area: lighting
kind: fix
status: queued
date: 2026-12-14
tasks: ["178"]
tags: [mist, lamps, dungeon, scattering, measurement]
what: "The 178 mist (r1) measured brighter than no mist on the PC: far third 18.3 vs 5.8, middle 82 vs 30. The full room was a flat tan haze with a hard straight edge across the back wall."
why: "Per-step lamp light still reached 14 m (the torches' full range), and the fog colour and sun terms gave every bit of mist its own light. The 2.2 m bank at 1.4 per metre was opaque below 1.8 m and clear above, which drew the edge."
how: "lampsAlong (now off by default, for dark places): no fog colour or sun term, lamps only within lampReach (1.5 m), fading to 0 at the edge. room_air density per air: full 0.45, knee 1.0, low 1.2."
purpose: "A mist meant to add mystery is checked in numbers: with mist, the far region is no brighter than without it, and the middle is at most 10% brighter."
---
PASS test (same build): far-third mean with mist <= no mist; middle mean <= no mist x 1.1. MIST=old keeps r0's look for the three-way sheet. Follows lighting/mist-takes-lamp-light-where-it-is.
