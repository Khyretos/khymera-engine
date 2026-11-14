---
id: editor/every-demo-opens-in-the-editor
title: Every demo and game opens in the editor, with its effects, sounds, scripts and events
area: editor
kind: fix
status: merged
date: 2026-11-14
tasks: [158]
tags: [editor, demos, effects, particles, sounds, scripts, events, scene-tree]
what: "Kees could not open a demo in the editor and see how it was made: particle effects, where they sit and when they emit or finish, sounds, scripts and events were not listed."
why: "Kees wants to open any demo, see how it is built and fix small things by hand instead of asking; the demos are the reference for how his games are made."
how: "Every demo and game opens the editor with F2 or KKE_EDITOR=1. The scene tree lists effects (emitting, one-shot or done, layers editable live, Play again / Stop / Copy as YAML), particle pools with fill and owner, sounds (file, who played it, position, volume, loop, reach), scripts (what they made, hooks and timers with file and line, Open and Reload) and events (how often they ran, who listens). Markers show effects and sounds in the scene view. Owners come from kke/EditorWatch.h."
purpose: "When a demo or game looks wrong, open it in the editor first: every system it uses should be visible and editable there. A new module must list its own things in the editor."
source: "Kees 2026-11-14 18:30 UTC: \"every demo should be openable in the editor, and one should be able to see like the particle effects that are emitting, or the moment they are done, or where they are placed\""
settings:
  - name: KKE_EDITOR
    default: 0
    range: 0 or 1
    does: "1 opens the editor at start; F2 toggles it while running"
proof: [showcase/editor/task158/]
related: [editor/handles-over-a-running-game]
---

## What happened

Round 158-1 opened all 36 programs (demos, games and the editor itself) for
200 frames each with the editor open: all ran and exited cleanly. The audit
table counts lights, models, bodies, effects, pools, sounds, scripts, events
and modules per program. The editor costs about +0.09 ms per frame.

## Still open

Cloth, water, sea, synty, flying and farm show 0 models: their modules do
not list their own things yet (round 158-2). Effect edits are not saved per
game yet, and sound volume is not editable yet (158-2).

## How to check it

The task 158 audit opens every program with KKE_EDITOR=1 and writes one row
each; a program that does not open, or a module that lists nothing, shows up
as a 0 or a failed run.

## Lesson

A demo is only a reference if you can open it and see every piece of it.
Every module must report what it made to the editor, or it is invisible
there.
