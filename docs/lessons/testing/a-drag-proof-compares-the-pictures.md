---
id: testing/a-drag-proof-compares-the-pictures
title: "G350's 'the mouse turns the preview' is proved by the pictures before and after a drag"
area: testing
kind: technique
status: queued
date: 2026-12-14
tasks: [G350]
tags: [uitest, proof, preview, drag]
what: "G350 (a model file picked shows a 3D preview that the mouse turns) waited for a person on the PC: nobody had a step that drags on the preview."
why: "A turned preview is only seen, so a log line can't show it; the two pictures can."
how: "proof_1206.py check G350: pick models/torch.obj in the Project panel, find the ##turnPreview button, take a picture, drag 150 px across it, take another, and count the preview's pixels that changed (pass at 2% or more)."
---
Run: `tools/editor/uitest/run.sh proof OUT` with `UITEST_ARGS="--only G350"`.
