---
id: assets/an-exports-packs-are-in-its-runtime-folder
title: "Exports ran on stand-in blocks: their packs are in the runtime folder"
area: assets
kind: fix
status: queued
date: 2026-11-25
tasks: [196c]
tags: [export, isolation, asset-catalog, packs, verify]
what: "Five exported games logged 'asset catalog: 0 assets' while their folders held the pack models; the dungeon ran on plain blocks."
why: "A sent game must look like the game. The export check counted these runs as passing, because nothing warns when a catalog is empty."
how: "ScriptModule::startCatalogScan asked only <project>/assets/synty (R7 isolation); an exported game's project is runtime/games/<name>, its packs are in runtime/assets/synty. khy::scriptPackFolder gives an exported game that folder (its own copies beside the scripts first). export_game.py --verify (Linux folder and AppImage), proof_table.py and the Windows check now fail an export that ships pack models and logs the empty catalog."
purpose: "A check that only counts warnings and outside reads passes a game with no art. Check that the art that was shipped is the art that was found."
kees: "Everything must work in the exported game"
source: "found while proving the dungeon texture fix (2026-11-25): the exported run said 18 pieces missing"
proof: [tests/test_isolation.cpp, tools/packaging/test_export_game.py]
---

## What happened

R7 (2026-11-25) made a script game's catalog read only the project's own `assets/synty`. In a
developer run that is the demo's folder. In an export the same code looks at
`runtime/games/dungeon_demo/assets/synty`, which does not exist: the packs travel in
`runtime/assets/synty`. The scripts asked for their pieces by name, got none, and stood blocks in.

## The fix

`engine/src/AssetCatalog.cpp`: `scriptPackFolder(project, exported, runtime, recording)`, used by
`ScriptModule::startCatalogScan`. `tools/packaging/export_game.py`: `empty_catalog()`,
`missing_art()`, `art_left_behind()`.

The same rule had blinded the export's art recording run: its scripts found no packs either, so only
the models the sources name and each pack's atlas were cooked, and destruction's wire fences wore the
atlas instead of `Fence_Alpha.tga`. The recording now reads the whole packs (`KHY_RECORD_PACKS`).
A catalog count above zero and no warning did not show it: the picture did.

## How to check it

`khy_tests --gtest_filter=Isolation.*`; export a demo with `--assets --verify` and read the
exported run's log for `script: asset catalog: N assets` with N above 0, then look at a picture.

## Lesson

When a rule narrows where files are read from, run the exported layout too, not only the source
tree: the two put the same files in different places.
