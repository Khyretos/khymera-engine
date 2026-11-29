---
id: assets/bake-id-mask-materials-and-find-renamed-textures
title: "Store weapons render grey: find renamed textures by their words, bake ID-mask colours"
area: assets
kind: fix
status: merged
date: 2026-11-15
tasks: [202b]
tags: [unity-store, polytope, textures, materials, id-mask, import]
what: "The Polytope swords rendered plain grey in the spar. The FBX names 'PT_Medieval_Weapons_Texture_01_mask.png' in the author's old folder; the pack ships 'PT_Weapons_Texture_01_mask.png' in another, and that file is only an ID mask: the colours live in the material."
why: "A store pack that looks grey looks broken, and many packs (Polytope's whole line) colour by mask + material colours instead of a painted texture."
how: "The model loader's last fallback finds an image whose name's words are all in the wanted name (or the other way round) with the same last word and three or more shared (ModelAsset.cpp closestByWords). tools/unity_store/unity_materials.py bakes an ID-mask material (mask texture + slot colours like _METAL1COLOR) into khy-baked/<material>.png: each mask pixel's key colour picks a slot, albedo = base texture x the .mat's slot colour in linear light, unused space grown from its neighbours. Models in the same product line that nothing else dresses get that bake as their whole look ('*'), which models.load('unity:...') now honours."
purpose: "Any game using Unity-store packs: textures renamed since export are still found, and mask-coloured packs show their colours without a custom shader."
kees: "the swords render plain grey (202 PC run, 2026-11-15)"
source: "202 PC run (spar-polytope.log: texture not found); pack and shader facts read on the PC (pack-info.txt, polytope-weapons-shader-notes.txt); fixed in task 202b"
settings:
  - name: closestByWords
    default: "same last word, >= 3 shared words, all words of one name in the other"
    range: "fixed"
    does: "how far a renamed texture may differ; a different last word (mask vs base) is never taken"
  - name: ID_MASK_SLOTS tolerance
    default: "0.1 (0 for a few slots), as RGB distance 0..1"
    range: "per slot, from the pack's shader"
    does: "how close a mask pixel must be to a slot's key colour"
proof: [tests/test_model_asset.cpp]
---

## What happened

The 202 PC run loaded the Polytope swords, but they were grey. The log had one "texture not
found" for `PT_Medieval_Weapons_Texture_01_mask.png`. The pack's file is
`PT_Weapons_Texture_01_mask.png`, and it is an ID map of 22 flat key colours (82% unused white);
`PT_Weapons_Texture_01_base.png` holds four greys. The material `PT_Weapons_Material` gives each
key's colour (METAL1-4, WOOD1-3, LEATHER1-3, PAINT1-3, GEMS1-3, FEATHERS1-6); the shader multiplies
base x colour, later slots winning.

## The fix

- `ModelAsset.cpp`: `closestByWords` as the loader's last texture fallback.
- `unity_materials.py`: `ID_MASK_SLOTS` (key colour, slot, tolerance: facts from the pack's shader,
  no shader code), `bake_id_mask`, `id_mask_textures`; same-product-line models get the bake as '*'.
- `ScriptBindings.cpp`: a `unity:` model's texture override falls back to the '*' look.

Re-run on the PC: `python3 tools/unity_store/unity_materials.py assets/unity-store --only "<pack>" --force`.

## How to check it

`ModelAsset.ARenamedTextureIsFoundByItsWords`. A synthetic pack (mask + base + the real .mat)
bakes metal to light steel (154,164,160) and wood to dark brown (40,16,11). In the spar the swords
show steel blades, brown wooden grips and leather wraps.

## Lesson

When a store model is grey, read its material before blaming the path: a mask texture is not an
albedo. Bake the pack's own colours once at import, and look textures up by their words, not the
author's folder.

## Soucouyant result (2026-11-15)

Merged at 6228f059 (0 warnings, 3122 pass). No texture-not-found in the log, and the swords show their colours. Proof: showcase/3d-gameplay/task202b/spar-polytope.mp4. Open: the brown grip barely shows in dark dungeon light.
