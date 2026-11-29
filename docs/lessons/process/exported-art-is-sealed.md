---
id: process/exported-art-is-sealed
title: "Exported art could be lifted out: one sealed bundle, and no cooked art in caches"
area: process
kind: fix
status: queued
date: 2026-11-26
tasks: [223]
tags: [export, packaging, cooked, assets, licences, cache]
what: "In every export, CC0 art, fonts and sounds were ordinary files that tar, unzip, unsquashfs or 7z hand out; and exported games wrote the meshes of cooked (paid) FBX models into the player's model cache, unencrypted."
why: "Some licences allow art inside a game only; a sent game must not give its files away."
how: "The export packs every picture, model, animation and sound into runtime/assets.kkpack (khy_cook --bundle), leaving empty files with their names so finding art by name works unchanged; readAssetFile reads the bundle, and loaders that read files themselves (sky, heightmap, glTF buffers, aseprite, LUT, picture sizes) now go through it. The model cache asks the file, not the decrypted bytes, whether it is cooked."
purpose: "One place reads art, so sealing it is one change; check what a program writes on the player's PC, not only what is shipped."
kees: "Players cannot extract them with ordinary tools"
source: "extraction test of the batch 48 and 62 exports, 2026-11-26"
proof: [tests/test_asset_bundle.cpp, tools/packaging/test_export_game.py]
---

## What happened

`unzip` and `7z` on an exported game gave its CC0 pictures, sounds and fonts; the model cache of an exported game held
files naming paid models.

## The fix

`khy/AssetBundle.h`; `--loose-assets` keeps the old layout for art whose licence allows it.

## How to check it

Export a game and look in its folder: `runtime/assets.kkpack` and empty files. `KHY_ASSET_TRACE` and `--verify` run it.
