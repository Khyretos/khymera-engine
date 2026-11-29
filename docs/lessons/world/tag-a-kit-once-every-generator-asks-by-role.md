---
id: world/tag-a-kit-once-every-generator-asks-by-role
title: "Tag a pack once: generators ask for pieces by role and tag, on the kit's own grid"
area: world
kind: fix
status: merged
date: 2026-11-15
tasks: [171]
tags: [procedural, generator, kit, synty, dungeon, city, tags, grid, module, weapons, grip, editor]
what: The dungeon generator named its pieces by file and assumed a 4 m cell; POLYGON_Dungeon's walls and tiles are 5 m, so walls overlapped a metre at every corner. The rule book's keys and gates were placed before the cell was set, on a 1 m grid. The town named its street pieces by file too.
why: A generator that knows file names works for one pack and hides its assumptions (the module, which way a wall runs, where a weapon's handle is); measured once and written down, those facts serve every generator and every pack.
how: "khy/Kit.h: one assets/kits/<pack>.kit.json a pack, made by ./khy kit guess from the names (category after SM_/SK_, the first word that names a thing, refiners such as Wall then DoorFrame = a doorway, describing words kept as tags, game tags interactable/pickup/garbage/openable/sittable from 158-6) and the PC's measured bounds (footprint in cells, pivot, sockets, the module = the plainest wall's width rounded to 0.5 m). Generators call kit::pick(kit, {role, tags, not-tags}): the plainest match. The dungeon's cell defaults to the kit's module, a measured piece that is not one cell wide is scaled to it, and the cell is set in the first stage so the rule book's markers land on the same grid. The city's street pieces come from CityKit.h. Weapons get a grip (hilt, guard, edge/face/point strike) from their kind, their pivot (Polytope's swords hang from the hilt) and, measured, their shape."
purpose: "Any generator and any pack: ask the kit for 'a wall', 'a door with bars', 'a torch that is not hand-held'; never hard-code a file name or a module. A person fixes a miss once in the kit file (\"by\": \"hand\") and a new guess keeps it."
kees: "tag kit pieces once so every generator can use them"
source: Kees 2026-11-15 03:44 + 03:47 UTC; plan research/souls-dungeon-tools.md section 3 "Kit tagger"; TASKS.md 171
settings:
  - name: "dungeon --cell"
    default: "0 (the kit's module: 5 m for POLYGON_Dungeon; 4 m without a kit)"
    range: 0 .. 10 m
    does: the grid cell; measured floors and walls are scaled to it, so another size never leaves gaps or overlaps
  - name: "dungeon --kit"
    default: POLYGON_Dungeon
    range: a pack with a kit file, or none
    does: which pack's tags pick the pieces; none uses task 170's built-in names
  - name: "Want.fits"
    default: "false"
    range: flag
    does: only pieces measured to whole cells (a half wall or a 7 m arch is left out)
proof: [tests/test_kit.cpp, engine/include/khy/Kit.h, engine/src/Kit.cpp, engine/src/GenDungeon.cpp, demos/crowd_demo/src/CityKit.cpp, tools/kit/main.cpp, engine/src/modules/EditorKitUi.cpp]
related: [world/one-command-makes-a-world, world/generators-emit-markers-not-meshes, world/no-seams-between-placed-pieces, animation/hold-a-weapon-by-its-hilt-found-from-the-guard]
---

## What happened

Task 170's dungeon dressed its grid with pieces named in the code and a 4 m cell, marked
"unmeasured". The PC's listing (1460 models) showed POLYGON_Dungeon's SM_Env_Wall_01 is 5.24 m wide
(-0.15 .. 5.09, pivot at its start) and SM_Env_Tiles_01 is 5 x 5 m from its corner: every wall
stuck a metre into the next one. The rule book of task 195 put its keys, doors and cracked walls
in a stage before dress() set the cell, so they stood on a 1 m grid while the pieces stood on 4 m.

## The fix

Every pack gets a kit file of tags, made once by `./khy kit guess` and fixable by hand. The guess
reads the name's words and the measured bounds; the module comes from the plainest wall. The
dungeon asks the kit by role and tag (and its cell is the kit's module), the town's street pieces
come from CityKit.h, and the editor's Kit panel shows it all read-only. The cell is now set in the
first stage of both dungeon generators.

## How to check it

`./khy_tests --gtest_filter='Kit.*'`: the guess on known names, footprint/pivot/sockets from bounds,
grips from kind, pivot and shape, round trip with a hand fix kept, every shipped piece tagged with a
hit rate over 90% and over 90% agreement with the checked samples, the dungeon built from tags alone
on a 5 m grid with its keys on the grid, the city's pieces from tags. By hand: `./khy kit report
POLYGON_Dungeon --needs dungeon`, `./khy gen dungeon --seed 42` (notes: pieces from the kit tags).

## Lesson

Never put a pack's file names or module in a generator: tag the pack once (role, tags, measured
size, sockets, grips), let generators ask for "the plainest wall" or "a door with bars", and take
the grid from the kit's own measures. Set shared measures in the first stage, before anything places.
