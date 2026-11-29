---
id: effects/decals-found-like-textures
title: A game's own decal textures are looked for in its folder, then the packs
area: effects
kind: fix
status: open
date: 2026-11-29
tasks: [224]
tags: [decal, texture, assets, path]
purpose: A game ships its own decals (mud, paint) in its folder like its other art.
what: decal.place("mud") only found assets/decals/mud.png under the run folder, never under games/<game>/assets/decals.
why: DecalTextures built the path itself instead of resolving it like model textures.
how: ScriptModule::decalTexturePath resolves the name with resolveTexture (game folder, then packs) and hands the renderer the path.
source: engine/src/modules/ScriptSurfaces.cpp
---

Built-in names (scorch, splat, ...) pass as they are; a name not found anywhere stays a name, so the old run-folder
place still works.
