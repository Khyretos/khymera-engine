---
id: cloth/making-cloth-come-to-rest
title: Making simulated cloth come to rest (the steps)
area: cloth
kind: technique
status: merged
date: 2026-11-08
tasks: [earlier]
tags: [cloth, sleep, rest, jolt]
what: The steps that made Jolt XPBD cloth plus our self-collision settle.
why: Cloth that never stops looks broken.
how: Each step in the body is backed by a test.
source: thread lesson file clothes/lesson-cloth-rest.md
---

## The lesson as written by its thread

Cloth that never stops moving looks broken. That holds even when nothing is going through anything else. These are the steps that worked in khymera-engine's ClothSystem, which uses Jolt XPBD soft bodies plus our own self-collision pass. Each step is backed by tests in tests/test_cloth_settle.cpp.

1. **Measure first.** Write a test that drops the cloth, lets it settle, and then prints four things over the last 2 seconds:
   - the mean speed per step,
   - the fastest vertex and where it is,
   - how many edges pass through the cloth,
   - whether the cloth fell asleep.

   Cloth is chaotic, so a single number means little. Look at where the fastest vertices are.
2. **Leave a rest band for contacts.** Do not push two layers that are close (but not crossed) out to the full thickness on every pass. The solver pulls them back on the next step, so the layers jitter forever. Inside the band, from 0.8 x the thickness upwards, only stop them coming closer. Push them out only below the band. This took the jitter out of the shirt's armpit: the fastest vertex there went from 770 mm/s to under 100. Don't make the band too wide. At 0.5, three sheets pressed over a ball slipped through each other (900 crossings, against 0 at 0.8).
3. **Untangle real tangles, not creases.** If an edge goes through a triangle that sits right next to it (a corner of the triangle is joined to the edge), that is a sharp fold at mesh resolution, not a tangle. Pushing it out makes it fold back on the next step. Skip those cases.
4. **Use calm damping.** When the cloth is nearly at rest and no wind is blowing, take a little speed off it each update, so it stops within a few seconds. A gust or a hit releases the damping at once.
5. **Give the cloth something to rest on.** A shirt hem resting on the rounded end of a capsule slides around underneath it forever. Make the body proxy longer, the way a dress form is. Look at where the fast vertices are before you blame the solver.
6. **Look for periodic jolts.** Print the fastest vertex every step over many seconds. If the jolts repeat at a fixed interval, find what runs at that interval:
   - **Every 32 steps:** the extra collision sub-steps switching off after 30 calm updates, which let a pinched armpit cross again and snap back. The fix is to keep the sub-steps on twice as long each time that happens.
   - **Right after falling asleep:** the game "moved" the kinematic arms to the same pose every frame, and Jolt's MoveKinematic woke everything touching them. The fix is to set zero velocity instead when the pose doesn't change. After that, the shirt slept at 0.0 mm/s.
7. **Things that did not work:**
   - Limiting how many times untangle may try each vertex. Big tangles were left behind.
   - Letting go of repeatedly undone crossings when sub-steps are on. Tangles spread, and speed went from 8 to 19 mm/s.

Test: `KHY_SHIRT_FAST=1 ./khy_tests --gtest_filter='ClothSettle.*'` prints the fastest vertices. `KHY_SETTLE_WHERE=1` prints where edges pass through the cloth.

From the thread lesson file clothes/lesson-cloth-rest.md.
