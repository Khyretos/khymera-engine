---
id: editor/run-toggles-need-absolute-switches
title: Editor run commands that toggle a saved pref give different pictures per machine
area: editor
kind: fix
status: merged
date: 2026-11-21
tasks: [158]
tags: [editor, screenshots, blueprint, prefs]
what: KHY_EDITOR_RUN=scene.blueprint toggled the saved blueprint pref, so on a machine where it was already on the 158-9 pictures showed the normal view
why: a proof picture has to look the same on every machine, or "done" cannot be checked
how: KHY_EDITOR_BLUEPRINT=1 or 0 sets the layout for that run only and never saves it
purpose: a run that must show the Blueprint layout gets it every time, whatever the machine's saved choice
settings:
  - name: KHY_EDITOR_BLUEPRINT
    default: unset
    range: 1 on, 0 off
    does: sets the Blueprint 2D-plan layout for this run, not saved
proof: []
---

## What happened

The 158-9 pictures from the PC did not show the Blueprint layout although the run listed `scene.blueprint`.
The command flips the saved pref (`prefs.json`, "blueprint"). Cause is inferred, not yet confirmed on the PC.

## The fix

`KHY_EDITOR_BLUEPRINT=1|0` (EditorModule.cpp, next to KHY_EDITOR_WORKLIGHT) sets it for the run, unsaved.
A cloud run with it on showed the four-way layout.

## How to check it

`KHY_EDITOR_BLUEPRINT=1 KHY_SHOTS=120:bp.png ./khy editor`: the picture has the game view plus top, front and side plans.

## Lesson

For pictures and tests, use an absolute switch (set on or off), never a command that toggles something that is saved.
