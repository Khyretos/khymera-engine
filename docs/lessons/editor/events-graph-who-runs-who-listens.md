---
id: editor/events-graph-who-runs-who-listens
title: Events graph - who runs each hook event and who listens, as wires
area: editor
kind: technique
status: merged
date: 2026-11-15
tasks: [158]
tags: [editor, events, hooks, hook.Run, hook.Add, graph, scripts, debugging]
what: The editor listed events and their listeners one at a time in the inspector, but not who runs them, so a script's own event chain (Think runs Door, Door runs Alarm) could not be followed.
why: "Editor backlog (158-3): an events graph between rounds; Kees: every setting and connection visible in the editor."
how: "hook.Run in the Lua bootstrap counts who ran each event (the running script's path, or empty for the engine's C++) into firedBy; ScriptVM::Listing::firedBy carries it. EditorEventsUi.cpp lays out three columns (runs it, event, listens) as invisible buttons with boxes and bezier wires, wire width by log(count), hovered ends lit, click picks the scene row, double-click opens the listener's file. Rebuilt from the listing twice a second, with a name filter."
purpose: Follow which script or engine event triggers which code, without reading every script.
settings:
  - name: refresh
    default: 0.5 s
    range: "EditorEventsUi.cpp"
    does: how often the graph reads the listing again
proof: [showcase/editor/task158-events/]
---

## What happened

The scene tree's Events group showed each event's meaning, run count and
listeners, one event at a time. Who ran an event was nowhere: a game's own
events (hook.Run in a script) looked the same as the engine's.

## The fix

`engine/src/ScriptVM.cpp` (bootstrap `hook.Run` keeps `firedBy`),
`kke/ScriptVM.h` (`Listing::firedBy`), `engine/src/modules/EditorEventsUi.cpp`
(the view), View > Events Graph, and a button on an event in the inspector.

## How to check it

`ScriptVM.ListingSaysWhoRanEachEvent`: a script's Think hook runs "Door"; the
listing says the engine ran Think 3 times and relay.lua ran Door 3 times. By
hand: `./kke demo dungeon_demo` with the editor, palette "Events Graph":
engine (C++) wires into Think and the other engine events, the dungeon's
scripts listen on the right.

## Lesson

Count who fires an event where it is fired (one table bump in hook.Run), not
by scanning sources: it catches events built from strings and events run by
C++, and costs nothing when nobody looks.
