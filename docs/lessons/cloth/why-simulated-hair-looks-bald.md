---
id: cloth/why-simulated-hair-looks-bald
title: Why simulated hair looks bald, and three cheap fixes
area: cloth
kind: technique
status: merged
date: 2026-11-08
tasks: [earlier]
tags: [hair, strands, density]
what: Hair looks bald when too few hairs are drawn, not when the physics is wrong.
why: Kees saw almost bald hair types.
how: Count drawn hairs per area; see the body.
source: thread lesson file hair/phase1/lesson.md
---

## The lesson as written by its thread

Games simulate a few hundred guide strands and draw many hairs around each.
Hair looks bald when too few hairs are drawn, not when the physics is wrong.

1. Count drawn hairs per area, not per guide. A real head has ~100,000
   hairs; a game head needs ~15,000-25,000 drawn ribbons. With 160 guides
   x 32 hairs (5,000) the scalp shows. Set "hairs per cm2" and give each
   guide its share of the scalp (cell area ~ 0.866 x spacing^2).
2. Skin each drawn hair to up to 3 nearby guides (inverse squared distance
   of the roots, Chai et al. 2016), so gaps don't open between clumps.
   BUT where two guides part (either side of a face), a blended hair hangs
   between them like a curtain. Fix: fade the neighbour's weight as the
   two guides separate (keep it while they are < 1.5x their root distance,
   drop it by 3x). Test it: count ribbon vertices in a box in front of the
   face (2,872 without the fade, 0 with it).
3. Lift drawn hairs a few mm off the head sphere just past the root
   (smoothstep over the first ~3 lifts of length). Volume can add more.

Also: a coil that unwinds as its guide stretches draws as a straight
spike when the solver stretches it for a moment; keep a minimum share of
the coil radius (0.35).

Check yourself: write the test so it FAILS without the fix (we did: the
face test failed with the fade turned off), then passes with it.

From the thread lesson file hair/phase1/lesson.md.
