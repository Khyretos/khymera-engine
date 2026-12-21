---
id: editor/the-2d-base-kit-is-rebuilt-from-nodes-only
title: "The 2D base kit's game is rebuilt from nodes only and run in a Blank project"
area: editor
kind: fix
status: queued
date: 2026-12-21
tasks: [234]
tags: [editor, nodes, lessons, 2d, tilemap, proof]
what: "U4b round 1 proved the 3D walker nodes with lesson n5. The 2D half was still owed: no graph made the 2D base kit's game (tile level, running and jumping bean, sword, red bean, coins, door) from nodes, so nothing showed the 2D nodes can build it."
why: "LIST 21 Dec: U4b round 1 passed, the 2D base is still owed (round 2 of 3)."
how: "Lesson graph n6 'Base' in tests/test_node_lesson.cpp (buildBase) uses the editor's library by node title and pin: six sprite sheets of the kit's Kenney pictures, Paint a tile map with the kit's nine rows, a 2D body for the bean (Run, Jump on Space, 2D camera), a sword body kept beside it, a red bean, four coins from a list, a door, Coins text, and E with the sword touching the red bean beats it. The test checks it compiles clean; check_node_lessons.py --only base runs it with a D then E tape."
purpose: "The 2D nodes are proven the same way as the 3D ones: one graph makes the kit's game and that game runs in a fresh project."
proof: [tests/test_node_lesson.cpp, tools/lessons/check_node_lessons.py, docs/NODES.md]
source: "EDITOR, U4b round 2, 21 Dec"
---

## How to check it

On a PC build of 149e44c85 or newer: `khy_tests --gtest_filter=NodeLesson.TheBase*` passes. Then `python3 tools/lessons/check_node_lessons.py --only base --bin <a throwaway copy of the build's bin> --keep` says "the base graph ran clean". Look at the three pictures: in base-early the brick level, the green bean with the sword beside it and a coin. In base-coin the camera has moved right, "Coins: 1" and the red bean ahead. In base-beaten the red bean is gone and "The red bean is beaten" is on screen.

## The lesson

A kit game is the yardstick for a node library: rebuild the kit from nodes alone, run it in a Blank project, and compare the pictures with the kit.
