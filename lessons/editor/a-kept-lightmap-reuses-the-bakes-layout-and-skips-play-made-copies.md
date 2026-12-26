---
id: editor/a-kept-lightmap-reuses-the-bakes-layout-and-skips-play-made-copies
title: "A kept lightmap draws with the bake's own layout and skips paint and play-made copies"
area: editor
kind: fix
status: queued
date: 2026-12-21
tasks: [87]
tags: [editor, lightmaps, android]
what: "Round 2 drew CB's baked light but froze the game about 40 s (all 519 copies unwrapped again), drew black road paint (paint hid the ground and itself in the bake), waited 30 s for 28 legendary-crate ring marks the editor's match had made, and the phone build carried no lightmaps/ and no .khy/project.json."
why: "Row 87 round 3 (BUILD desktop A/B and the phone thread on 451b063b5)."
how: "The bake writes lightmaps/<name>.layout and the game draws with it. Bake leaves out copies spawned after 5 s of play and flat paint lying on a copy. Copies whose ids differ are found by key. khy_add_game copies lightmaps/ and .khy/project.json, and build_apk.py sets aside names aapt2 drops."
purpose: "A level baked in the editor shows its baked light at once in the game and on the phone, with clean floors."
proof: [engine/src/Lightmap.cpp, engine/src/modules/ModelModule.cpp, engine/src/modules/ScriptIds.cpp, engine/src/modules/EditorLightsUi.cpp, tests/test_lightmap.cpp, tests/test_art_guard.cpp]
source: "EDITOR, row 87 round 3 on 451b063b5"
---

## How to check it

`khy_tests --gtest_filter=Lightmap.*:ArtGuard.TheApkPackerKeepsNamesAapt2WouldDrop`, then proof-recipe.md "Row 87
round 3": re-bake the CB arena (the tip counts paint and play-made copies left out), the log says "the bake's
layout" with no gap, the floors are clean, A and B differ, then the same on phone P12.

## The lesson

Keep what a slow step produced, not only its inputs: a bake's layout is cheap to store and dear to make again. And
bake only what the level is: paint and things the game makes while it runs are not, and a bake taken during play
holds them.
