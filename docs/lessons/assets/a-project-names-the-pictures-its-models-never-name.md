---
id: assets/a-project-names-the-pictures-its-models-never-name
title: "A project names the pictures its models never name, so its own art copy has them"
area: assets
kind: fix
status: queued
date: 2026-12-06
tasks: [G246]
tags: [assets, gather, synty, pet, farm, textures]
what: "Pet Companion drew every pet with the wrong pictures (G246). Its assets/ copy (and the farm demo's) was gathered on 22 Nov and holds the dog file and clips but not one POLYGON_Dogs picture."
why: "The dog file names no pictures (its materials only say Labrador_01): the engine finds them by material name, and the other coats are picked by a name built in code. gather_assets only copies what a project names; the pack look and engine-picture steps came on 25-26 Nov, after these copies were made."
how: "DogBody.cpp and FarmModule.cpp name the folders as globs (POLYGON_Dogs/Textures/*.png, .../AltTextures/*.png) so gather_assets copies them; DogBody warns when a dog material has no picture. Test: test_gather_assets test_a_picture_folder_named_in_cpp_comes_whole. Re-run gather_assets on projects gathered before 26 Nov."
purpose: "When a model looks wrong only inside a project: compare its MANIFEST.md with the pack, then name what the model never names."
---
Copies already there are left alone, so re-running gather_assets only adds what is missing.
