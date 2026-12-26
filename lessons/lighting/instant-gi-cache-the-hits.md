---
id: lighting/instant-gi-cache-the-hits
title: Make GI instant by caching what the rays hit
area: lighting
kind: technique
status: merged
date: 2026-11-08
tasks: [earlier]
tags: [global illumination, probes, bounce]
what: In a static level probe rays hit the same surfaces every sweep; only the light changes.
why: Instant bounce light at low cost.
how: Trace once, keep the hits as surface patches, relight them; see the body.
source: thread lesson file instant-bounce/lesson.md
---

## The lesson as written by its thread

1. **Find what stays the same.** Probe rays in a static level hit the same surfaces every
   sweep; only the light on those surfaces changes. Trace once and keep the hits as surface
   patches (cell of ~1 m plus the side the normal faces). Each probe keeps its share of each
   patch per SH coefficient.
2. **Make the sky linear.** Escaped rays see the sky. Project the sky to 9 SH coefficients
   each frame (over the same ray directions), and keep a 4x9 matrix per probe of how its
   escaped rays see each coefficient. A sunset or a mood change is then one small matrix
   multiply per probe.
3. **Cache shadows by what moves.** Visibility to a lamp only changes when the lamp moves.
   Keep falloff x facing x visible per patch per lamp, so a lamp's intensity or colour is
   free. Retest the sun only after it turns past a threshold, a slice a frame.
4. **Bounce from last frame (Jacobi).** Each patch reads the probes' previous values. Each
   frame adds a bounce, and a few frames reach a multi-bounce result.
5. **Test against the slow reference.** N updates must equal an N-bounce bake (within 3%
   here). A picture next to a fresh bake is the visual proof.
6. **Licence first:** Lightsprint is AGPL, so build from the papers (Enlighten 2010) and write
   your own code.

From the thread lesson file instant-bounce/lesson.md.
