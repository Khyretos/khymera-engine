---
id: cloth/sewing-panels-with-physics
title: Sewing cloth panels with a physics engine
area: cloth
kind: technique
status: merged
date: 2026-11-07
tasks: [earlier]
tags: [cloth, sewing, seams, garments]
what: Two flat panels pulled together along seams round a body.
why: Garments are made this way.
how: Each stitch is a stiff edge constraint whose rest length shrinks from the current gap; see the body.
source: thread lesson file clothes/lesson-sewing.md
---

## The lesson as written by its thread

Problem: two flat cloth panels must be pulled together along seams around a body.
1. Model each stitch as an extra edge constraint between the two vertices, stiff
   (compliance 0), whose REST LENGTH starts at the current gap and is driven to 0
   over time (smoothstep, shoulders first). Do not set it to 0 at once: the
   panels snap and fold.
2. While sewing: gravity 0 and heavy damping (20). Without damping a 1% pull per
   step moved panels 31 cm and the shirt crumpled.
3. Hold fully shut for ~0.2 s, then WELD (union-find over stitched pairs, one
   vertex at their middle) BEFORE turning gravity on. Seams held only by
   constraints opened to 18 mm under the shirt's own weight; welded they can't.
4. Test the result over many inputs (8 style settings), not one: a single case
   passed or failed on 0.4 mm of sleeve size (chaotic sensitivity).
Check: max stitch gap < 10 mm before welding, no vertex inside the body.

From the thread lesson file clothes/lesson-sewing.md.
