---
id: assets/test-with-the-target-asset-set
title: Test with the same assets as the target machine
area: assets
kind: method
status: merged
date: 2026-11-14
tasks: [121b, 46c]
tags: [assets, mixamo, cloud, pc, reproduce, clips]
what: "The cloud said the ledge hands were inside the wall in 2 frames, the PC said 380: the cloud's Mixamo copy was missing one clip."
why: A fix measured on a different asset set measures a different game.
how: Rebuild the PC's exact clip set in the cloud (same files, same names) before measuring; then each fix could be measured (379 -> 26 -> 1).
purpose: Before tuning a game's look or motion, check that the asset set matches the machine that will judge it.
source: job sheet TEST-121b
related: [animation/ledge-hang-hands-on-the-edge, testing/no-stand-in-poses-in-videos]
---

## Lesson (tested)

Test with the same assets as the target machine. Rebuilding the PC's exact clip set in the cloud reproduced
379 of 503 frames at once. Also: two files named "Hanging Idle.fbx" and "Hanging Idle (1).fbx" are different
clips, but a simple-name lookup merged them (first found wins).
