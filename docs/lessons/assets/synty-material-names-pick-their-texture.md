---
id: assets/synty-material-names-pick-their-texture
title: A Synty material that names no image must not fall back to the shared atlas
area: assets
kind: fix
status: merged
date: 2026-11-14
tasks: [156b, 156c]
tags: [synty, textures, materials, atlas, polygon shops, walls, import]
what: Every upper wall of the town's shops (POLYGON Shops SM_Bld_Base_Wall*) drew as a dark face crossed by orange and yellow bands, in the old town too. Their brick material is called A_Wall<N> (A_Wall22, A_Wall26, A_Wall34) and points at no file, so the loader gave it the pack's shared colour atlas, whose UVs don't match those faces.
why: Wrong textures read as broken geometry ("the faces seem to be wrong"); it also hid the facade styles' tints.
how: "When loading a pack piece, look at each material's name before falling back to the atlas: A_Wall<N> means one of the pack's own wall images (a file with 'wall' and the number N in its name); use that (ModelLoadOptions::textureOverride). If no such image is found, give the material a plain colour (no texture) that tints, never the atlas. Count both in the demo's log so a run shows which happened."
purpose: Any Synty (or other) pack piece whose material names a texture by convention instead of by file; map the name to the file, else a plain colour, and check with kke_model_info that 'texture' isn't empty before trusting the atlas.
kees: in the town demo i can see the new buildings but the faces seem to be wrong or at least the texture you can see dark and a orange and yellow line
source: Kees 2026-11-14 23:36; soucouyant's face check (showcase/3d-gameplay/task156b/faces/)
settings:
  - name: buildings log line
    default: "Shops wall bricks (A_Wall materials): N with their own image, M in a plain brick colour"
    does: says whether the walls found their images (M should be 0 when the pack's wall images are installed)
proof: [showcase/3d-gameplay/task156b/faces/]
related: [world/buildings-from-a-grammar-on-the-kit-grid]
---

Also checked with a data test (tests/test_town_kit.cpp `LivingTown.EveryOutsideWallFacesOut`): every
outside wall of the town shows its +z face to the street, so the fault was the texture, not the
placement. Fix in demos/crowd_demo/CrowdDemoTown.cpp (wallNumber, wallTexture, kitModel).

## Soucouyant result (2026-11-15)

Merged with 156b and 156c. Some walls are still partly dark after 156c;
the 156 thread is on it.
