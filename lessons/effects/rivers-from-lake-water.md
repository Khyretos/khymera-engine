---
id: effects/rivers-from-lake-water
title: Rivers from lake water
area: effects
kind: technique
status: merged
date: 2026-11-02
tasks: [F87]
tags: [water, rivers, reuse]
what: Rivers reuse the ocean shader's wave formulas on different geometry.
why: Reuse before writing.
how: See the body.
source: thread lesson file lessons/river-water.md
---

## The lesson as written by its thread

1. Reuse before writing. The ocean shader already had every wave formula. A river is the same water on different geometry. The only change needed was one shader line: `pos.y = level + inPosition.y`. The sea's grid has y = 0, so the sea and lakes look exactly as before.
2. Use what the terrain tool already returns. `terrain.river` gives its path at the water's height (bed + 0.8 x depth). Build the water from that path; don't sample the ground again.
3. Paths from grid walks zigzag at 45 degrees. A few passes of 1/4-1/2-1/4 neighbour averaging, with the ends fixed, give smooth curves. After smoothing, clamp the heights to "never higher than the point upstream", so water never climbs.
4. Make the ribbon a bit wider than the visible water line (here 1.4 half-widths against about 1.35). The banks cover the edge through the depth test, so the edge never shows as a hard line.
5. Wave length follows fetch. A lake keeps waves under 1/5 of its size. A river keeps them under half its half-width, which gives ripples, not swell.
6. For pictures, add a camera VIEW option to the scene script instead of hunting for a frame in a flight. `compare_rendering.py --view river` puts every rendering mode on the same water.

Tested: 2 new tests (heights follow the path, nothing beyond the banks, the water doesn't climb a bump, the ribbon geometry). 57 water/ocean/terrain tests pass. Pictures from the meadow and the alpine valley on llvmpipe show water filling the channel up to the banks.

From the thread lesson file lessons/river-water.md.
