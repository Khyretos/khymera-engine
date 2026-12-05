---
id: world/trees-are-grown-into-free-space
title: "Trees are grown into free space, each branch as thick as what it carries"
area: world
kind: technique
status: queued
date: 2026-12-05
tasks: [rule]
tags: [terrain, trees, procedural, space colonization, pipe model, world building, foliage]
what: "Kees, 5 Dec: check the shared papers (space colonisation trees, a Japanese plant ecology paper) for world building."
why: "Every tree in a world was a copy of a pack model; a forest read as stamped, and nothing let neighbouring trees shape each other."
how: "khy/TreeGrowth.h: growTree/growForest fill a crown envelope with points, grow nodes towards the points that pull them (influence, kill distance, step, tropism), stop when the points are used up; radii from the tips down by r^n = r1^n + r2^n; nodes moved half way to their parent. treeModel makes bark tubes on parallel-transport frames and crossed leaf cards. Lua terrain.tree{...} returns a model for terrain.scatter."
purpose: "Procedural plants: grow them into the room they have, and size every branch by what it holds up; shared room shapes neighbours."
kees: "Please check if any of these tips help with algorithms, like better foliage placements."
source: "Runions, Lane and Prusinkiewicz, Modeling Trees with a Space Colonization Algorithm, 2007. Shinozaki, Yoda, Hozumi and Kira, the pipe model theory, Jap. J. Ecol. 14, 1964."
related: [world/scatter-grows-in-clumps]
---

## Lesson

Grow plants into free space and size each branch by what it carries: the crown fills its room and neighbours give way.

## Proof

tests/test_tree_growth.cpp: the same tree every time, most crown points reached, r^n = r1^n + r2^n at every fork,
two trees 4 m apart keep to their own sides. The look is [theory] until a PC run.
