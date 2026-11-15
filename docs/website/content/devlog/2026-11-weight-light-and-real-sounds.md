---
title: "November 2026: weight, light and real sounds"
date: 2026-11-14
description: Walls break where they are hit, characters move with weight, a town and a dungeon light themselves at night, and every sound comes from a real library.
---
November went into making what was already there feel right: heavier,
darker where it should be, and never faked where the real thing fits in
the frame budget.

## What landed

- **Real fracture.** A hard hit now cuts a wall where it lands, instead of
  along lines decided beforehand. Learned from Müller, Chentanez and Kim's
  2013 paper on volumetric approximate convex decompositions, written anew
  ([Breakable props](/docs/BREAKABLES/)). A wrecking ball swings into a
  building, and a jackhammer street with many loose stones holds 60 fps.
- **Animation with weight.** Clip switches no longer pop (inertialization),
  feet stay planted, turns happen in the right order and the body settles
  after a move. A walking tour shows the body reacting to the world
  (`walk_demo`).
- **A town that lights itself.** Two hundred street lamps, a light in every
  open shop and in every lit flat, all through clustered lights, with
  moonlight and lamp pools that fade with distance
  ([A living town](/docs/LIVING_TOWN/)).
- **A dungeon by torchlight.** Real darkness, lamps that fade with the
  square of the distance, and a carried torch (`dungeon_demo`).
- **Ground mist that reacts** to gusts, wakes and the wind, without rings
  when you look down on it.
- **Real sounds.** Impacts, steps and ambience now play recordings from a
  sound library through named sound events in a data file; the old
  synthesized sounds remain as the fallback ([Audio](/docs/AUDIO/)).
- **Touch controls that say what they do,** and a demo panel that fits on
  a phone ([Touch](/docs/TOUCH/)).
- **Editor panels keep their share of the window** when you resize it.
- **A plain message on a CPU without AVX2** instead of a crash, in the
  terminal and in a window, plus a build for older CPUs you can make
  yourself ([Platforms](/docs/PLATFORMS/)).

- **Every demo and game opens in the editor,** with its effects, sounds,
  scripts and events listed and editable.
- **Wave Function Collapse in the engine.** Dungeons, town blocks and rooms
  grown from kit pieces with adjacency rules, fixed cells and backtracking,
  in square, hex and 3D grids; a dungeon takes under a millisecond to make
  ([WFC](/docs/WFC/), `wfc_demo`).
- **A town from one seed** with rules for each kind of building and checks
  that reject a house without a roof or a door, walls that carry their
  pattern across joins, and rooms and gardens dressed with WFC.
- **One command makes a world.** `./kke gen dungeon --seed 42`, or `gen.run`
  in Lua, runs a generator in stages and gives the same layout for the same
  seed; a dungeon takes under a millisecond ([World generators](/docs/WORLD_GENERATORS/)).
- **A first voxel world** you can dig and build in (`voxel_demo`,
  [Voxels](/docs/VOXELS/)).
- **One demo for every world algorithm** (`worlds_demo`): 11 scenes with 37
  small demos, from noise hills and voxels to WFC towns, each scene one file
  that doubles as the example.
- **A lessons database** that records why each setting is what it is, for
  people and for AI helpers ([Lessons](/docs/lessons/)).

## Next

Walking tall on straight knees with the feet on the ground, stairs climbed
foot over foot, and a walking route with a crawl and a balance beam. Then the
procedural worlds toolkit: voxels, smooth and sharp surfaces, terrain detail
far away and WFC, each in its place and working as one
([the plan](/docs/PROCEDURAL_WORLDS/)), with a voxels demo and one showcase
demo for every algorithm.
