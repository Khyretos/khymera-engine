---
id: animation/clips-carry-blend-shape-weights
title: A clip's blend shape weights play with the clip
area: animation
kind: technique
status: queued
date: 2026-11-23
tasks: [F25]
tags: [gltf, blend-shapes, face]
what: "glTF animations with weights channels were skipped, so a face animated with shape keys stayed still."
why: Artists animate faces with shape keys in Blender; a loader that drops them makes the clip look broken.
how: "The loader samples weights channels per target name into the clip, ModelModule::clipMorphs applies them while the clip plays, and the model cache version moved to 6."
purpose: Export a Blender shape key animation as glTF and play it; no code needed.
proof: []
---

## What happened

The F25 note said "weights animated inside a clip" was not yet done.

## The fix

`ModelAnimation::morphNames` and `morphFrames`, filled from `weights` channels, and `ModelModule::clipMorphs`. Test: `Morph.ReadsAClipsWeightsChannelByTargetName`.

## How to check it

Run the test; the playing side needs a model on screen, which the PC can film.

## Lesson

Name the weights by target, not by index, so clips from a different export still find the shapes.
