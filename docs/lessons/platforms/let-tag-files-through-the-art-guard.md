---
id: platforms/let-tag-files-through-the-art-guard
title: The package's art guard lets tag files through by rule, not by loosening it
area: platforms
kind: fix
status: merged
date: 2026-11-16
tasks: [171]
tags: [packaging, art, synty, licence, kit, guard, release]
what: After task 171, package.sh refused every package. Its paid-art guard matches any path with "polygon" or "/SourceFiles/" in it, and the new kit tag files are named after their packs (runtime/assets/kits/POLYGON_Dungeon.kit.json, POLYGON_City_SourceFiles.kit.json). The play folder stayed on an old build.
why: The guard is what keeps Synty and Unity store art out of anything shared; a file of names and sizes is not art, but widening the guard's patterns would let real meshes slip through too.
how: "The guard moved to tools/packaging/art_guard.sh (package.sh calls it). One explicit allow rule: a file directly in runtime/assets/kits/ named *.kit.json whose top says \"format\": \"khy.kit\". A mesh renamed .kit.json, anything in a subfolder of kits/, and every other pack path are still refused. tests/test_art_guard.cpp plants each case in a stage folder."
purpose: "When a new kind of data file must ship next to the pack names (tags, listings), add one narrow allow rule to art_guard.sh with a content check and a test case; never loosen the pack patterns."
kees: "Synty stays local; commit only tags, never meshes"
source: PC packaging run after the 171 merge (2026-11-16); task 171 brief
settings: []
proof: []
---

## What happened

The 171 merge passed its build and 3201 tests, then `tools/packaging/package.sh` stopped with "refusing to package paid/third-party art" on the two POLYGON kit files. The guard's `*polygon*` and `*/SourceFiles/*` rules matched the file names, not any art.

## The fix

`tools/packaging/art_guard.sh STAGE` prints what looks like art and exits 1, 0 when clean. Let through: cooked files (KHYCOOK2), the CC0 `UAL1_Standard.fbx`, and kit tag files: directly in `runtime/assets/kits/`, named `*.kit.json`, starting with `"format": "khy.kit"`. The patterns themselves are unchanged.

## How to check it

`./khy_tests --gtest_filter='ArtGuard.*'`: the three shipped kit files pass; a Synty FBX path, an FBX in kits/, a kit file in a subfolder, a mesh renamed `.kit.json`, pack textures and a raw library sound are each refused and named.

## Lesson

Tag files named after a pack trip name-based licence guards. Allow them by exact place plus a content check, with a test that real art next to them is still refused.
