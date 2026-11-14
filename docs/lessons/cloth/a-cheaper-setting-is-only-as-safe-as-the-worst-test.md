---
id: cloth/a-cheaper-setting-is-only-as-safe-as-the-worst-test
title: A cheaper setting is only as safe as the worst thing you tested
area: cloth
kind: method
status: merged
date: 2026-11-12
tasks: [PF3]
tags: [cloth, performance, bed, sub-steps]
what: Three passes while still instead of six looked safe until a throw landed.
why: A setting tuned on the calm case breaks on the hard one.
how: Test the worst case before shipping a cheaper setting; see the body.
source: thread lesson file perf/pf3/lesson-r2.md
---

## The lesson as written by its thread

**Idea.** The Bed scene is slow because the cloth pass runs six times a step while layers press on each other. Layers that only lie still should not need six. So: run three while everything is still. On the three scenes it was tuned on, that made the Bed a third cheaper and nothing clipped.

**What went wrong.** "Still" was defined as: nothing undone for a quarter second, and nothing moving more than its own thickness between two passes. A review then tried what the tuning scenes never did: a second throw landing while the first layers "looked" still. A wool throw is thick (16 mm), so falling at 2 m/s it stayed under "its own thickness per pass". But the silk sheet under it is 4 mm thick, so the wool arrived eight silk-thicknesses an update, at half the passes, and went through the layers for good: 1,480 edges through in one update, and the pass never got them back.

**The fix.** Measure motion against the thinnest cloth in the scene, not the mover's own. Ask for a quarter second of real stillness, and start that clock again when a cloth is added. With that rule, in 79 extra runs no scene that stays apart without the option clipped with it. The price: a settling bed is rarely that still, so the saving fell from a third to about a tenth. The option now ships turned off.

**Try it (tested in tests/test_cloth.cpp).** `Cloth.AThrowLandingOnLayersAtRestGetsAllTheSubsteps` is the case the review found: put the old rule back (`kRestMotion = 100` and no reset when a cloth is added) and it fails with over 100,000 crossings undone; with the rule as it is, both sides undo the same 78. A second review then tried the counts nobody had tuned: 5 sub-steps at rest clipped too (the layers are pressed closer without a single crossing to warn of it), so only counts up to half are accepted. To check a scene of your own:

```bash
E="KKE_CLOTH_TIMING=60 KKE_CLOTH_SCENE=bed KKE_CLOTH_TOUR=0 KKE_SEED=1 KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 KKE_FIXED_DT=60 KKE_QUIT_AT_FRAME=840"
env $E KKE_CLOTH_REST_SUBSTEPS=0 ./cloth_demo 2>&1 | grep "timing over"
env $E KKE_CLOTH_REST_SUBSTEPS=3 ./cloth_demo 2>&1 | grep "timing over"
```

Each line says the pass time, how many updates took the rest count, and how many crossings were undone, over 60 updates: add the lines up. Cheaper with about as many crossings undone means the option suits that scene (the bed: 13 against 15, which is scatter; layers let through show as thousands).

**Takeaway.** A speed-up that trades safety for time is tuned on the cases you thought of and fails on the one you did not. Before trusting it, have someone else throw things at it. And when the safe version saves little, say so and leave it off: a small honest gain beats a big one that clips.

From the thread lesson file perf/pf3/lesson-r2.md.
