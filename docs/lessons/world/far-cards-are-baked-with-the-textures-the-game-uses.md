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
how: "kke_impostor loads a pack model with packLoadOptions (as the game does); a project copy of a few pack FBX files with no Textures folder (b68: crowd_demo) is looked up by its pack path in every --catalog folder and KKE_ASSETS_DIR (kke bake passes assets/synty). A pack model whose pictures are still missing gets no card (--allow-plain forces one), animation-only files are skipped. ModelModule leaves out a card that records missing pictures; older cards are used. [theory]"
purpose: "Any offline bake (cards, lightmaps, thumbnails): load the asset exactly as the game does, and record what the bake had."
proof: [tests/test_impostor.cpp, tools/impostor/main.cpp, engine/src/modules/ModelModule.cpp]
source: "TASKS G109 (Kees 2026-11-26 15:11 NL)"
related: []
---

## How to check it

On the PC: `./kke bake crowd_demo --all`: no line says "no card written" for a tree or a building, the wolf's
clips say "animations only, skipped", the exit code is 0; then fly over the town: green crowns, coloured roofs.

## Lesson

A bake must make a game look better or leave it as it was, on any machine: when it cannot find what the game
draws with, it writes nothing and says so. b67 and b68 showed both ways it goes wrong: cards baked without the
pack's pictures drew grey and then white, and a check that drops old cards without a good bake to replace them
only swaps one wrong look for another.
