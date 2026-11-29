---
id: assets/one-variable-names-the-asset-root
title: "One variable names the asset root for a build on another disk"
area: assets
kind: fix
status: queued
date: 2026-11-23
tasks: [rule]
tags: [assets, build-folder, env]
what: "KHY_ASSET_ROOT names the folder that holds assets/, so a program built on another disk finds every asset kind without a symlink."
why: "The search walked five folders up from the working directory and the executable, which never reaches a repository on another disk, and each asset kind had its own variable."
how: "findAssetFolder(s) and findAssetFile look at KHY_ASSET_ROOT after the per-kind variables: root/<relative>, or the root's own folder when it is assets/ itself; a root that is not a folder is logged once and listed among the places searched."
purpose: "When a search has a fixed walk, give it one explicit override for the whole family, and make a wrong override say so instead of falling through quietly."
proof: []
---

## What happened

PC batch 21 built on a disk the repository is not on; the exe could not find assets/ and the PC made a symlink. Nothing in the program said where to look instead.

## The fix

`KHY_ASSET_ROOT` (docs/ASSETS.md). Test: `AssetCatalog.AssetRootFindsAssetsFromABuildOnAnotherDisk`.
