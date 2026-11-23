---
id: process/edit-a-diagram-through-one-class
title: "The Process window, the kids' menu and the tests all edit through one class"
area: process
kind: technique
status: queued
date: 2026-11-23
tasks: [209]
tags: [gpmn, editor, layout, kids]
what: "kke::ProcessEdit is the only way a game process diagram is changed: add, join, remove, set, undo, check, save; the window only draws it."
why: "A window that edits the diagram itself cannot be tested headless, and a second front end (the kids' build menu) would copy its rules and drift."
how: "ProcessEdit refuses nonsense in plain words (no way into Start, none out of an end, none across an act's edge), snapshots the JSON for undo, re-validates lazily, and layoutProcess puts what comes first on the left (a depth-first walk drops loop edges, rows follow the neighbours' average)."
purpose: "Build every new front end for processes (the kids' menu, a gamepad cursor) on ProcessEdit; a screenshot run of the window is the only thing that needs a GPU."
proof: []
---

## What happened

Task 209f: the window was written last, after ProcessEdit and its ten tests; the editor run in the cloud (lavapipe) found one drawing mistake (a closed outline given a bare flag number), the logic had none.

## Watch for

`gui::DrawList::addPolyline` takes `gui::DrawFlags::Closed`, not a number: a bare 1 raised "Did you swap thickness and flags?" every frame.
