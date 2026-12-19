---
id: editor/material-pictures-come-from-a-description
title: "G696: the Inspector's material picture rows come from a description"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G696]
tags: [editor, inspector, parts, materials, textures]
what: "A material's Texture, Texture size and Texture tint rows (what breakables made of it wear, material_looks.json) were hand-written in the Inspector, with the sRGB/linear conversion typed inline."
why: "MaterialInfo's look fields were never described in khy/EngineKinds.h; materialKind covers only the physical numbers."
how: "parts::materialLookKind() describes texture (text), textureSize (0.05..20 m) and textureTint (a colour, linear light); materialLookValue reads them from a MaterialInfo (its sRGB tint as linear), materialLookChange makes a MaterialLook with only the changed field (back to sRGB) for ScriptModule::setMaterialLook. The Inspector makes the rows with describedProps; the drop target and the picture list stay on the Texture row."
purpose: "Everything the editor edits is described once (docs/PARTS.md), and the colour conversion lives in one place."
---
Proof: test EngineKinds.AMaterialsLookIsDescribedAndAChangeSetsOnlyThatField; Inspector picture of a breakable's material look rows before and after on one build, and a texture picked from the list showing on the pieces as before.
