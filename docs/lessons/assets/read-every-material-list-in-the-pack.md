---
id: assets/read-every-material-list-in-the-pack
title: Read every material list of a pack, one-line slots too, before calling an image missing
area: assets
kind: fix
status: merged
date: 2026-11-15
tasks: [156g]
tags: [synty, textures, materials, material list, polygon shops, walls, bricks, import]
what: "The Shops walls stayed plain brick colour though their brick images were installed. The pack keeps its lists one folder down (Shops/, Generic/) and the catalog read only the root; and building packs write a slot on one line, 'Slot: Mat (ImageName)' without extension, or '(Uses custom shader)'."
why: "A missing texture reads as a broken or unfinished building; the fix before this one (156e) was right but never ran, because the list it relied on was never read."
how: "AssetCatalog::scan reads every *MaterialList*.txt at the pack root or one folder down; a mesh listed in two lists keeps the entry that names more images. parseMaterialList turns 'Name (Image)' into the slot's Albedo ('No ...' names none, 'Uses custom shader' sets customShader). materialListImage() finds the file by name, then by name without extension (CatalogPack::imageStems, so a list naming a .psd finds the .png), then for a custom-shader slot by the slot's own name."
purpose: "Any asset pack whose textures are assigned by a side file: find every copy of that file, parse each of its layouts, and match images by name without extension before falling back to a colour."
source: "PC batch 14 report (2026-11-15): the A_Wall lookup line; the lists in the project files (living-town-POLYGON_Shops_*_MaterialList_*.txt)"
settings:
  - name: buildings log line
    default: "Shops wall bricks (A_Wall materials): N with their own image, M in a plain brick colour (no image found)"
    does: M is 0 once the bricks are found
proof: [showcase/3d-gameplay/task156g/]
related: [assets/synty-material-names-pick-their-texture, assets/modular-walls-continue-their-pattern, assets/probe-before-guessing-asset-conventions]
---

Two layouts of Synty's MaterialList file exist side by side:

- nature packs: `Slot: Tree_Mat_03` then one line per map (`_Leaf_Texture: leafPatch_04.tga (_Leaf_Texture)`);
- building packs (Town, Shops, Office, City): `Slot: PolygonShops_Mat_Base_Brick_White_01 (PolygonShops_Building_Brick_White_01)`,
  the image's name in brackets without its extension, or `(No Albedo Texture)`, or `(Uses custom shader)`.

POLYGON Shops' `SM_Bld_Base_Wall_01` is in both of its lists: Shops' names the white brick twice,
Generic's names two custom-shader slots. The entry naming more images wins, whatever order the files
are read in. Code: engine/src/MaterialList.cpp, engine/src/AssetCatalog.cpp (scan, materialListImage,
meshTexture), demos/crowd_demo/src/CrowdDemoTown.cpp (wallImageFor). Tests: tests/test_material_list.cpp
`MaterialList.ReadsTheBuildingPacksOneLineSlots`, `AssetCatalog.ShopsWallsFindTheirBrickImages`.
Check on a machine with the packs: the buildings log line says 0 in a plain colour, and a close still
of a shop wall shows brick courses.

## Soucouyant result (2026-11-15)

Merged with 156g (PC batch 17, HEAD 3e7b40c5, 3002 pass): 0 plain bricks left in the town, 60 fps.
