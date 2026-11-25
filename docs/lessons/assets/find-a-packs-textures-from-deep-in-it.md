---
id: assets/find-a-packs-textures-from-deep-in-it
title: "A model finds its pack's Textures folder however deep it sits"
area: assets
kind: fix
status: queued
date: 2026-11-25
tasks: [221]
tags: [textures, synty, fbx, missing texture, warning, pack, search]
what: "Demos with Synty models logged 'texture not found': the FBX names the artist's drive (U:\\Dropbox\\SyntyStudios\\...), and the loader only looked beside the model and one folder up, while a Synty pack keeps models in Models/<kind>/ and images in Textures/ (and Textures/<kind>/) at its root."
why: "Kees: zero warnings; no demo may warn."
how: "textureSearchDirs: the model's folder, then up to 4 folders up a Textures/textures/Texture/texture folder and its sub-folders, by file name; it stops at the project (game.json) or its assets folder, so a game never reads outside its own files (R7)."
purpose: "Every imported pack whose files name a path that isn't on this computer."
kees: "no warnings"
source: "Bake thread 2026-11-25 (crowd_demo). Test ModelAsset.APacksTexturesFolderIsFoundFromDeepInIt."
related: [assets/bake-id-mask-materials-and-find-renamed-textures]
---

## Lesson

An artist's path in a model file means nothing on another computer; the
file name does. Look for it where the pack keeps its images, walking up
from the model, and stop at the edge of the project.

## Proof [theory until the PC run]

Test: a model in assets/POLYGON_Test/Models/Characters finds its image in
POLYGON_Test/Textures/Alts; an image beside the assets folder is not used.
