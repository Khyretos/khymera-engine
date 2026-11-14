---
id: editor/systems-list-themselves
title: Systems list themselves so the editor can show every demo
area: editor
kind: fix
status: merged
date: 2026-11-14
tasks: [158]
tags: [editor, scene tree, particles, sounds, scripts, meshes, liquids, demo panel]
what: Every demo opened in the editor (F2), but the scene tree showed only models and lights. Effects, sounds, scripts, events, cloth, water and melting blocks were invisible, and the demo's own panel covered the scene view.
why: Kees wants to open any demo, see how it is built (where each effect is, when it emits, which script does what) and fix things by hand instead of asking.
how: Each system adds itself to a small registry when made (kke/EditorWatch.h) with the module that made it; the editor only reads it. The demo panel's rows show as an editor tab.
purpose: Any new particle library, mesh, liquid, sound or script shows up in the editor with no editor code in the game.
settings:
  - name: editor::kMarkerNear / kMarkerFar
    default: 25 m / 45 m
    range: metres
    does: markers (lamps, effects, sounds) fade out between these distances; a picked one always shows
  - name: editor_effects.json
    default: none
    range: file next to the game's scripts
    does: effect layer numbers saved from the editor, laid over the effect of that name in every library
  - name: KKE_EDITOR_DUMP
    default: unset
    range: file[:frame]
    does: writes what the scene tree lists, for audits (tools/editor/audit_demos.sh)
proof: [showcase/editor/task158/]
---

## What happened

Round 1 audit: all 34 demos and games opened in the editor, but cloth, water, melt,
particles and others showed 0 objects. The crowd demo's editor cost 20 ms a frame
with 30,000 models. On the PC, the "Scripts (Lua)" panel floated over the scene
tree (an old imgui.ini kept it floating), the crowd demo's own settings panel sat
over the scene view and about 60 lamp markers cluttered the town.

## The fix

- `kke/EditorWatch.h`: ParticleEffects, ParticleLibrary, DynamicMeshRenderer,
  SphereImpostorRenderer and FluidSurfaceRenderer add themselves when made and
  remove themselves when destroyed (developer builds). The owner is the module
  whose code runs (Application sets an OwnerScope around each module call), or the
  module that first draws it. A demo may name one: `editor::watch::name(ptr, "Flag")`.
- Meshes note how and where they were last drawn (cheap: once per editor frame).
- ScriptVM::listing() gives hooks and timers with file and line; AudioMixer voices
  carry their file, volume and reach; AudioMixer::setGain changes a voice's volume.
- ParticleLibrary::setEdits lays saved layer numbers over effects in every library,
  also after a game reloads the effect (curves, onDeath and trails stay as made).
- DemoPanelModule::view() lists its rows; the editor shows them as a tab beside the
  inspector and hides the RmlUi panel while open.
- A module panel floating when the editor first sees it is docked once per run
  (even when an old layout left it floating), so it can still be pulled out.
- Big scenes: outline built once per frame, 400 rows per group, hover pick only
  when the mouse moves, the animation list scanned every 30 frames: 20 ms to 2.4 ms.

## How to check it

`tests/test_editor_watch.cpp` (registry, emitter states, live layer edit, voices,
script listing, saved effect edits, voice volume). `tools/editor/audit_demos.sh`
runs every demo and game with the editor open; report.md has a Meshes column.

## Lesson

The editor can only show what a system can list. Give each system a small way to
say "here is what I have now" (a registry it joins when made), then the editor
just reads. Build big lists once per frame and cap them.

## Soucouyant result (2026-11-14)

Round 158-2 merged at 3297eb0c: the Scripts panel is docked, the Crowds tab
sits beside the Inspector, the lamp markers no longer clutter the view, and
meshes are listed (water 3, cloth 28, ...). Still 0 meshes in audio, imgui,
physics, rmlui, synty_demo, character_creator, rollback_fight and sandbox
(round 158-3).
