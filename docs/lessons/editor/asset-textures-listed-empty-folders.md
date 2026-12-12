---
id: editor/asset-textures-listed-empty-folders
title: "The Asset studio's Textures listed a heading for every empty folder"
area: editor
kind: fix
status: queued
date: 2026-12-12
tasks: [G548]
tags: [editor, assets, textures]
kees: "A long list that says textures and then models and then textures for like 20 times, then none here match the filter."
what: "Textures showed each folder's bare name (textures, models, Textures, Textures ...) as grey text, also folders with no picture, so a game with many packs read as the same word twenty times with nothing to click."
why: "Every pack's Textures folder was listed by its folder name alone, read one level deep, and shown even when empty or when nothing matched the filter."
how: "Each folder opens as a group named after its owner (This game: textures, POLYGON_Town: Textures/Alts) with its count; folders read two levels down; empty ones are left out and counted once. The Models list starts with In this game, the models the open scene uses, always."
purpose: "One clear asset list that shows what each pack has and what the scene uses."
---
Proof: the CB editor's Asset studio before (bare textures / models headings) and after (groups with counts), same base. The cloud has no packs; Kees's PC with its Synty packs is where the twenty headings showed.
