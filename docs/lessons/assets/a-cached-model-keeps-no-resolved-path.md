---
id: assets/a-cached-model-keeps-no-resolved-path
title: "The model cache kept texture paths of the folder a file was first loaded from"
area: assets
kind: fix
status: queued
date: 2026-11-25
tasks: [196c]
tags: [model-cache, textures, isolation, export, gather-assets, synty]
what: "A dungeon run from the source tree looked for its wall textures in an old export folder (12 'Dungeons_Texture.psd not found' warnings) and drew untextured walls."
why: "A copy of a game is the whole game: nothing it loads may point at another folder on the PC, and a shared cache must not carry one copy's paths to the next."
how: "The model cache is keyed by the file's bytes and options, never by its folder, but it stored ufbx's `filename`: the texture path joined to the folder the file was first read from. It now stores the file's own absolute and relative strings (cache version 7, so old entries are parsed again). A written path is followed only inside the model's own folders (its project or assets folder, else the folder above its own, and the load's search folders); anything else is looked up by name there. gather_assets.py also brings a Synty pack's MaterialList_*.txt, the images it names for each copied model and the pack's first atlas, because the FBX names a .psd the pack never ships."
purpose: "Any cache keyed by content holds only what the content says. Resolve against a folder after the cache, every time, and keep the answer inside the project."
kees: "R7: a game reads only its own files"
source: "196c run on bin-b54 (2026-11-25): dungeon_demo warnings naming export/linux/dungeon_demo/runtime"
settings:
  - name: KHY_MODEL_CACHE
    default: "<user cache>/khymera-engine/models"
    range: "0 (off) or a folder"
    does: "where parsed FBX models are kept; entries older than version 7 are ignored"
proof: [tests/test_model_cache.cpp, tools/project/test_gather_assets.py]
---

## What happened

The same FBX bytes sit in the source tree, in every export and in every gathered project. The first
load wrote the cache with paths such as
`.../export/linux/dungeon_demo/runtime/assets/synty/Textures/Dungeons_Texture.psd`; every later load
of those bytes, anywhere, used that path. While the old export existed it was read from there; gone,
the texture was "not found".

The walls were also untextured for a second reason: the demo's own `assets/` folder held the models
without the pack's material list or atlas.

## The fix

`ModelAsset.cpp`: `textureRef()` keeps `absolute_filename` and `relative_filename`;
`writtenTexture()` resolves them beside the file being loaded and refuses a path out of the model's
own folders. `GltfAsset.cpp` follows image URIs by the same rule. `ModelCache.cpp`: version 7.
`gather_assets.py`: `copy_pack_look()`.

## How to check it

`khy_tests --gtest_filter=ModelCache.*:Isolation.*`: two copies of one model sharing a cache, the
second reads only its own folder. Gather again for a demo that was gathered before
(`python3 tools/project/gather_assets.py demos/dungeon_demo`), then run it: no texture warnings.

## Lesson

"Keyed by the bytes" is a promise that nothing about the place went in. A library that offers a
resolved path next to the written one will get the resolved one used by accident: test a cache with
two copies in two folders.
