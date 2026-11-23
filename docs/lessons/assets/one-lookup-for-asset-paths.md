---
id: assets/one-lookup-for-asset-paths
title: "Lua and C++ find a model through one list of places"
area: assets
kind: fix
status: queued
date: 2026-11-23
tasks: [rule]
tags: [models, scripts-dir, lookup]
what: "models.load in Lua missed a model in a scripts folder kept somewhere else and refused scripts/... paths, while the engine's loadAsset found both."
why: "The lookup was written twice and the copies grew apart, so a proof folder run with KKE_SCRIPTS_DIR loaded nothing from Lua."
how: "ScriptModule::assetFiles lists the places in order (a pack's copy, the game's folder, the scripts folder, scripts/... under it, the runtime folder); models.load, loadAsset and loadAssetData all walk it, and the scripts folder's models/ joins the asset catalog."
purpose: "When two entry points resolve the same kind of name, make them share one function, not two copies."
proof: []
---

## What happened

PC batch 20 ran the F25 proof (clip morphs) from a folder given by KKE_SCRIPTS_DIR. Its script called `models.load("models/head.glb")`, and the model sat in that folder's models/. Lua looked only in the runtime folder and the packs, so the load failed, though the C++ side would have found it.

## The fix

`ScriptModule::assetFiles(name)` returns the files a relative asset path can mean, each once and only those that exist. All three loaders use it. Test: `Mods.AssetPathsResolveInTheScriptsFolderToo`.
