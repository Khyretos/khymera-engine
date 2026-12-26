---
id: effects/water-that-looks-like-slime
title: When simulated water looks like slime, measure before tuning
area: effects
kind: method
status: merged
date: 2026-11-08
tasks: [F30]
tags: [water, mpm, fluids, tuning]
what: MLS-MPM water looked like gelatine and rendered as lumps.
why: Tuning by eye went in circles.
how: Measure what the water does first; see the body for what did and did not help.
source: thread lesson file liquids/lesson.md
---

## The lesson as written by its thread

**Situation.** MLS-MPM water (khymera-engine water_demo) looked like gelatine and rendered as lumps.

**What did NOT help (measured, then dropped):**
- lower or higher sound speed (stiffness), FLIP/PIC blending (noise at rest), bulk viscosity (no change);
- a pressure projection on the collocated MPM grid: checkerboard (hourglass) modes, the pool jittered and a closed box lost half its volume. Doing it properly needs a staggered MAC grid (Stomakhin 2014).

**What found the cause:** a small headless test. A 1.2 m channel, 12 cm deep, tilted surface, then the slosh height after 4 s, at three cell sizes:

| cell | wave left after 4 s |
|---|---|
| 5 cm (2.4 cells deep) | 23% |
| 3.5 cm | 41% |
| 2.5 cm | 47% |

Grid methods lose wave energy when the water is only a few cells deep. The fix is resolution (3.5 cm on a GPU), not a magic parameter. The test now guards it: `MpmWaterWaves.AWaveInAShallowPoolKeepsRunning`.

**The rendering half.** In screen-space fluids (depth splat, blur, shade), the bilateral blur keeps particle-sized bumps. The narrow-range filter (Truong & Yuksel, I3D 2018) drops neighbours that are far behind and clamps the ones in front, so flat water reads flat.

The catch: at a grazing view the depth climbs row by row, so a fixed range draws horizontal bands. The fix is to measure the range from a local plane, whose slope comes from the nearer one-sided difference about a quarter of the radius away. Use the plane only to choose the range; average the real depths. Averaging plane offsets turned the slope noise into speckle.

**Rule of thumb:** for "goo", check how many cells the water is deep, then look at the renderer's filter on a close, low camera.

From the thread lesson file liquids/lesson.md.
