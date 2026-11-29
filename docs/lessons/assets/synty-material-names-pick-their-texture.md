---
id: assets/synty-material-names-pick-their-texture
title: A Synty material that names no image must not fall back to the shared atlas
area: assets
kind: fix
status: merged
date: 2026-11-15
tasks: [156b, 156c, 156e, 156g]
tags: [synty, textures, materials, atlas, polygon shops, walls, import]
what: "POLYGON Shops' upper walls drew dark with orange and yellow bands. The material list gives them a tiling brick image, but a wall with a window or door is one part of several slots (its frame on the atlas), and the plain wall lists its brick twice; the catalog left every part of more than one slot to the shared atlas, whose UVs are not the brick's."
why: Wrong textures read as broken geometry ("the faces seem to be wrong"); it also hid the facade styles' tints.
how: "Two rules. (1) Engine, AssetCatalog::meshTexture: a part whose slots all name the same image gets that image (only slots that differ are ambiguous). (2) Demo, kitModel: for the A_Wall<N> surfaces, the image the piece's own material list names that is not the pack's atlas (wallImageFor), if a readable copy (.png/.tga/.jpg) is installed; else a plain colour that tints. Never the atlas. The log counts both."
purpose: Any Synty (or other) pack piece whose material names a texture by convention instead of by file; map the name to the file, else a plain colour, and check with khy_model_info that 'texture' isn't empty before trusting the atlas.
kees: in the town demo i can see the new buildings but the faces seem to be wrong or at least the texture you can see dark and a orange and yellow line
source: Kees 2026-11-14 23:36; soucouyant's face check (showcase/3d-gameplay/task156b/faces/)
settings:
  - name: buildings log line
    default: "Shops wall bricks (A_Wall materials): N with their own image, M in a plain brick colour (no image found)"
    does: says whether the walls found their brick images (M should be 0 when PolygonShops_Building_Brick_White_01 is installed as a .png or .tga)
proof: [showcase/3d-gameplay/task156b/faces/]
related: [world/buildings-from-a-grammar-on-the-kit-grid, assets/read-every-material-list-in-the-pack]
---

156c's first fix looked for a "walls_texture" image by the material's name (A_Wall<N>) and missed;
soucouyant still saw the bands on the 156c build.

Also checked with a data test (tests/test_town_kit.cpp `LivingTown.EveryOutsideWallFacesOut`): every
outside wall of the town shows its +z face to the street, so the fault was the texture, not the
placement. Fix in engine/src/AssetCatalog.cpp (meshTexture) and demos/crowd_demo/src/CrowdDemoTown.cpp (wallImageFor, kitModel). The
slots of every kit piece are in the pack's Shops_MaterialList_PolygonShops.txt (task 156e read them).

Task 156g: this fix never ran on POLYGON Shops: its lists are one folder down and write slots on one
line, so the catalog had no list for the pack. See assets/read-every-material-list-in-the-pack.

## Soucouyant result (2026-11-15)

Merged with 156e on soucouyant (PC batch 14, at a3ef56c7; the merge took 156e's side of this lesson).
