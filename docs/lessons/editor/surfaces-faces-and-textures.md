---
id: editor/surfaces-faces-and-textures
title: Surfaces - see a model's materials and faces, swap its texture per copy or per asset
area: editor
kind: technique
status: merged
date: 2026-11-15
tasks: [158]
tags: [editor, surfaces, materials, textures, atlas, faces, normals, backface, texture override, synty]
what: The editor could not say what a model is painted with or which way its faces point, and recolouring a wall meant another file or a script line.
why: "Kees (editor vision, 158-7): pick a wall, its front and back face shown, each mesh's material and textures in the inspector, swap a texture from a texture browser in Assets, kept per copy or per asset."
how: "The inspector's Surfaces section lists each material (colour, metallic, roughness, cut-out, albedo/normal/roughness/metallic/glow maps, missing files named) with the meshes and triangles on it. Show faces marks the 48 biggest triangles: green along the winding normal (front), red behind. Texture swaps the albedo for this copy (by its saved key) or every copy of its asset (by asset name), from the images beside its own textures or dragged from Assets > Textures; ModelModule::setTextureOverride draws it, editor_placed.json keeps it (textures, assetTextures) as game- or pack-relative paths, and ScriptModule puts it back whenever such a model is placed and at start for C++ models."
purpose: Recolour level pieces with the pack's own atlas variants and catch inside-out walls, without new files or code.
settings:
  - name: face marks
    default: 48
    range: kFaceMarks
    does: how many of the biggest triangles Show faces marks (cached per model)
  - name: images per folder
    default: 300
    range: kMaxTexturesPerFolder
    does: the texture lists stop there (a pack's Textures folder can hold more)
  - name: KKE_OPTION_SURFACE
    default: unset
    range: "1"
    does: dungeon demo only, a wall piece in front of the camera with Show faces on (pictures); KKE_OPTION_SURFACE_TEXTURE=<file> paints it
proof: [showcase/editor/task158-7/]
---

## What happened

Synty packs ship one atlas in several colourings (Texture_01_A, _B, _C), and
a wall piece is sometimes built facing the wrong way. Neither showed in the
editor: the inspector had no material list, and a recolour needed a script.

## The fix

`engine/src/modules/EditorSurfaceUi.cpp`: the Surfaces section, the face
marks, Assets > Textures (drag payload `KKE_TEXTURE`).
`engine/src/modules/ScriptSurfaces.cpp`: `setSurfaceTexture` (copy or every
copy; a copy's own wins), `applySurface` at every place a model is placed
(models.spawn, prefab.spawn, the editor's added models), `applyAssetSurfaces`
once at start, path storing and resolving. `EditorOverrides` gained
`textures` and `assetTextures`. Lua: `models.texture`, `editor.texture`,
`editor.faces`.

## How to check it

`EditorEdits.SavedPlacementsReadBackAndABadFileIsRefused` round-trips both
maps. By hand: `KKE_OPTION_SURFACE=1 KKE_EDITOR=1 ./kke demo dungeon_demo`:
the wall is framed with green face marks toward the camera side it faces; the
Surfaces section lists its material and the atlas; click another atlas under
Beside its textures: the wall recolours; Ctrl+S, restart: it is still that
colour.

## Lesson

Recolouring by swapping the atlas on the instance (one texture set per image)
keeps copies batched and the asset untouched; store the choice by the same
keys as the other edits so it comes back with the model, and show the faces'
winding as lines in the view, not as a shader mode, so it costs nothing when
off.

## Soucouyant result (2026-11-15)

Merged at 24d2619f (3094 pass): surfaces, front and back faces and texture swap per copy work in the editor. The proof pictures were too dark (wall barely visible); the editor thread is relighting and reframing them.
