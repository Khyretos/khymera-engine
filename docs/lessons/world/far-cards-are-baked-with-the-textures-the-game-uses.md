---
id: world/far-cards-are-baked-with-the-textures-the-game-uses
title: "A far card is baked with the textures the game draws the model with"
area: world
kind: fix
status: queued
date: 2026-11-26
tasks: [G109]
tags: [impostor, lod, trees, textures, synty, town]
what: "Kees 2026-11-26: the town demo's far trees look good in shape but are untextured. kke_impostor loaded each model with only its own folder (and --textures) to find pictures; the game finds a pack model's pictures through the asset catalog (the pack's atlas for Synty meshes that name none, the leaf and trunk pictures). A material without a picture baked in its plain colour, silently."
why: "A far tree that turns into a flat-coloured blob when it gets small is the first thing a fly-over shows."
how: "kke_impostor loads a model that is in a pack with packLoadOptions (as the game does): --catalog DIR, or the nearest folder above it named synty. The card records texturedMaterials / plainMaterials; the tool prints a note when a material baked plain. ModelModule leaves out a card that has fewer pictures than the model it stands for (and logs how to bake it again), keeping the mesh levels instead. [theory] that this is the town's cause: the PC bakes the town's cards again and looks."
purpose: "Any offline bake (cards, lightmaps, thumbnails): load the asset exactly as the game does, and record what the bake had."
proof: [tests/test_impostor.cpp, tools/impostor/main.cpp, engine/src/modules/ModelModule.cpp]
source: "TASKS G109 (Kees 2026-11-26 15:11 NL)"
related: []
---

## How to check it

On the PC: `./kke bake <town project> --all`, then fly over the town: far trees keep their leaf and
bark colours. A card baked by the old tool is left out with a log line naming the tree.

## Lesson

A bake that cannot find a texture must say so, and the game must not use what it baked.
