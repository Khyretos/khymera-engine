---
id: editor/a-copy-keeps-the-originals-texture
title: "Ctrl+D gave a Synty road tile the sign atlas: a copy keeps its texture and paint"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G901]
tags: [editor, synty, duplicate, texture, snap, kreative-destruction]
what: "KD draws its Synty road tiles with the road picture (models.texture; the FBX points at the sign atlas). Duplicate copied asset, place and tint but not texture or paint, so a street made longer with Ctrl+D showed signs. The snap popup also had no quick step that fits a kit piece."
why: "Kees 19 Dec: rebuild the KD street with more Synty from the editor."
how: "duplicateSelection calls ScriptModule::giveSurfaceTo (G899) before placing the copy: the texture kept for the original's key, else its live texture override, and its paint. Snapping steps popup: quick 0.25, 0.5, 1, 2.5 and 5 m steps and the picked model's longer side, so kit pieces land edge to edge."
purpose: "A copy is the thing as it looks: every per-copy look (texture, paint, tint) goes with Duplicate."
proof: [engine/src/modules/EditorBuilderUi.cpp, engine/src/modules/EditorViewport.cpp]
source: "EDITOR G901, 19 Dec"
---

## How to check it

KD in the editor: pick a road tile (after Move into Scene, or one placed and given the road texture in Surfaces), set
the snap step to "The picked one's length", Ctrl+D a few times: the copies line up edge to edge and show the road
picture, not the sign atlas.
