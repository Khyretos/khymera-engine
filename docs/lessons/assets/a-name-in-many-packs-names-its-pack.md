---
id: assets/a-name-in-many-packs-names-its-pack
title: "A model name in many packs: ASSETS.md picks the pack, and textures come along"
area: assets
kind: fix
status: queued
date: 2026-11-25
tasks: [223c]
tags: [gather-assets, synty, packs, textures, manifest]
what: "gather_assets.py took the first pack with a matching name (SM_Prop_Crate_01 is in 15 Synty packs), silently, and copied models without their textures (tech debt TD-24)."
why: "Each game keeps its own copy of what it uses (Kees's rule); a silent wrong pick or a model without its textures makes that copy wrong while the game still runs from the shared packs."
how: "pick() now goes: the path that ends like the wanted one; a pack-qualified name (POLYGON_Town/SM_Prop_Crate_01, every folder named must be in the path); the pack on the same docs/ASSETS.md line as the file name; any pack ASSETS.md names; else the first, with a warning listing the packs (also written under 'Guessed' in assets/MANIFEST.md). Only folders that differ between the candidates count, so 'Models' decides nothing. A copied .fbx/.gltf/.dae brings the texture names found inside it, an .obj its .mtl and the .mtl's maps, each from the folder nearest the model (its own pack)."
purpose: "Any game: say the pack once in docs/ASSETS.md (or write Pack/Name in the script) and the gathered copy matches what the game means."
kees: "PC run 2026-11-23: gather_assets took the first SM_Prop_Crate_01 of 15"
source: "TD-24 (tech debt list); fixed by the list thread on base-8e7ff0ee"
settings:
  - name: docs/ASSETS.md pack names
    default: "none: the first match and a warning"
    range: "any folder name of a pack, on the file's own row or anywhere in the file"
    does: "which pack wins when a bare name is in several"
proof: [tools/project/test_gather_assets.py]
---

## What happened

On the PC (2026-11-23) a gather for Chaos Buddies copied the first `SM_Prop_Crate_01` it found.
The game's docs say POLYGON_Construction; 15 packs have a file of that name. Nothing warned, and
the model's texture was not copied.

## The fix

`tools/project/gather_assets.py`: `Hints` reads the project's `docs/ASSETS.md`; `pick()` uses it
after the path-suffix and pack-qualified rules and warns when it still has to guess;
`copy_textures()` follows a model's texture names (and an .obj's .mtl) and copies them from the
model's own pack. The manifest gets a "Guessed" section.

## How to check it

`python3 -W error tools/project/test_gather_assets.py` (CI runs it): three packs with the same
crate, an ASSETS.md row, a qualified name, an .obj with .mtl. On the PC:
`python3 tools/project/gather_assets.py games/chaos_buddies --dry` prints no warning for the crate
and copies POLYGON_Construction's.

## Lesson

A bare name is a guess when packs share names. Name the pack once where people read it (the
game's ASSETS.md) and let the tool read the same line; when it must still guess, say so loudly.
