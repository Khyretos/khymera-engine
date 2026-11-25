---
id: assets/missing-synty-texture-gets-its-atlas
title: "A missing Synty texture gets its pack atlas, not any image named texture"
area: assets
kind: fix
status: queued
date: 2026-11-25
tasks: [156, 224]
tags: [synty, texture, atlas, fallback, material, psd]
what: "POLYGON_Shops' Generic SM_Bld_Base_* walls name PolygonShops_Walls_Texture_01.psd (never shipped); the name lookups matched on 'texture' and '01' and picked Generic_Water_Texture.png: walls drawn with water."
why: "Export thread 2026-11-25 (coordinator): map Synty materials to the pack's own atlas, stop matching on generic words, log what it picks."
how: "ModelLoadOptions::atlasForMissing (AssetCatalog::atlasFor): the missing file's first word ('PolygonShops') finds '<prefix>_Texture_01_A' (then _01, then the first variant) in any pack; it wins over the pack default. namedTexture drops texture/material/base/colour-like words; closestByWords needs two telling shared words (not 'texture', 'tex' or numbers); a pack default is never a water/grass/sky/leaf detail image. Every fallback pick is logged (Assets: 'material X names Y, which isn't here: using Z')."
purpose: "Any asset-store pack whose FBX names the artist's own files."
source: "Tests AssetCatalog.AMissingSyntyTextureGetsItsPacksAtlasNotWater, ModelAsset.AMissingTextureGetsItsAtlasNotAnyImageWithTextureInItsName."
related: [assets/find-a-packs-textures-from-deep-in-it]
---

## Lesson

A name match is only as good as the words it matches on. Words every file has ("texture", "01") make
everything a match; match on the words that say which one, and when the file named is simply not there,
use the atlas its own prefix names.

## Proof [theory until the PC shop walls are looked at]
