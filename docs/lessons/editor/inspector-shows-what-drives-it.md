---
id: editor/inspector-shows-what-drives-it
title: The inspector shows what drives a thing
area: editor
kind: fix
status: merged
date: 2026-11-14
tasks: [158]
tags: [editor, inspector, animation, state machine, scripts, console, output]
what: A character's inspector showed only where it stands and its file; its animations, state machine and scripts were in other panels with nothing pointing there. The Output log looked like plain text, not a console.
why: To fix a character by hand you need to see what moves it (what plays, which machine state, which script) from the character itself.
how: Model inspectors add Animation (each layer's state, time, weight; the player's values; Open in Animation), State machine (machines made with model or thing = it, the active state; Open in State Machine) and Scripts (the spawning script, the events it hooks; Show the script). Output draws in a dark framed well, monospace, with level tags and red or amber bars.
purpose: Start from the thing on screen and reach every system that drives it in one click.
settings:
  - name: console colours
    default: back 0.055/0.047/0.078 sRGB, frame 0.27/0.235/0.376
    range: fixed (a console stays dark in light themes)
    does: the Output panel's well; level tags ERR (red), WARN (amber), INFO (blue), DBUG/TRCE (grey)
proof: [showcase/editor/task158-3/]
---

## What happened

Kees picked the walking character and saw position, file and size; nothing said it
had a player, clips or a script. The Output panel was text on the panel colour.

## The fix

`EditorModule::characterExtras` (EditorWatchUi.cpp) reads the same lists the
Animation and State Machine panels use (`animSources`, `ScriptStateMachine::machines`,
the script listing) and only for the picked model, so it costs nothing per frame
for the rest. `showAnimation` / `showStateMachine` now prefer the exact name
("crate #12" is not "crate #123"). Output: EditorShellUi.cpp `outputPanel`.

## How to check it

Pick the character in a demo with anim.* (dungeon, walk): Animation lists what plays
and its values; Open in Animation shows the same player. The editor audit
(`tools/editor/audit_demos.sh`) opens every program with the inspector up.

## Lesson

An inspector should answer "what makes this do that?": list the systems that act on
the picked thing, with a button to each, instead of making the user know where to look.

## Later (158-4)

The PC run showed two gaps of the same kind: the showcase character still
showed no animation (its `kke::Animator` was not listed anywhere the editor
looks), and "Soft and breakable" was empty in the destruction and melt demos
(their walls are Jolt `ScriptBreakables` and the block a `MeltVolume`, not
FEMFX objects). The fix in both: the thing lists itself (or its owner lists it)
in a small registry the editor reads - `watch::add(name, animator, instance)`,
`editor::watch::addBreakables` from the ScriptBreakables constructor,
`addMelt` from the melt demo. Check an inspector claim against the demos that
really use the system, not the one the code was written for.

## Soucouyant result (2026-11-15)

Merged with 158-3 on soucouyant (PC batch 15, HEAD 679a709d, 2986 pass, 0 fail).
