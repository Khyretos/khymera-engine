---
id: editor/a-node-library-is-proven-by-a-whole-game
title: "A node library is proven by one small game built from it, run in a Blank project"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [234]
tags: [editor, nodes, lessons, walker, fight, proof]
what: "U4b (the node library can build a game) had its nodes in head: flat floor, put, colour, size and name a box, walker, fighter with an enemy mind. Each had its own test with stand-ins, but no graph used them together and nothing ran them in a real game."
why: "Row U4b was merged on theory only: the proof still owed was a picture of the walker and box nodes making a game (LIST, 20 Dec)."
how: "Lesson graph n5 'Arena' in tests/test_node_lesson.cpp is built from the editor's library by node title and pin, like n1-n4: a flat floor, four crates from Do it again, a gate given the name gate; a walker with the mannequin moved onto its feet (W A S D, Space jumps, Walk_Loop or Idle_Loop, camera follows); a guard and an enemy with an enemy mind that walks up and fights; both healths on screen; E finds the gate by name, lifts it and turns it green. The test checks it compiles clean and calls every new node; with KHY_WRITE_LESSON_DIR it writes arena.graph.json. tools/lessons/check_node_lessons.py --only arena runs it in a Blank project with a key tape and takes four pictures."
purpose: "Nodes made one at a time are proven when one graph builds a whole game from them and that game runs."
proof: [tests/test_node_lesson.cpp, tools/lessons/check_node_lessons.py, docs/NODES.md]
source: "EDITOR, U4b close-out 20 Dec"
---

## How to check it

On a PC build of cbeb2c006 or newer: `khy_tests --gtest_filter=NodeLesson.TheArena*` passes. Then `python3 tools/lessons/check_node_lessons.py --only arena --bin <a throwaway copy of the build's bin> --keep` says "the arena graph ran clean". Look at the four pictures: in arena-early there is a green floor, four crates, a grey gate, the mannequin, the guard and the enemy. In arena-walked the mannequin is nearer the gate. In arena-gate the gate is up and green. In arena-fight the enemy is next to the guard and the healths are on screen, at least one of them below 100. Not run here.

## The lesson

Test a set of game nodes the way a reader will use them: one graph that makes a game, run in a fresh project, with pictures.
