# The editor

The editor runs **inside the game**: you play, and the editor opens on top of the running game (F2). One program,
no separate tool to install. Everything the editor does is a command with an id, a tooltip and (often) a shortcut.
The full reference is [EDITOR.md](../EDITOR.md); this page is the map.

Start it: `cd build/bin && ./kke editor` (or press **F2** in any developer build, or `KKE_EDITOR=1`). It opens on the
**Projects** page: every demo and game; double-click one to open it ([EDITOR.md](../EDITOR.md) "The Projects page").

## What it can do

| Area | What you do | Where it is written |
|---|---|---|
| **Shell** | VS Code-like layout: activity bar, side bar (Scene, Files, Search, Systems), tabs, inspector, Problems and Output, status bar with frame time | EDITOR.md "The shell" |
| **Commands** | Command palette (Ctrl+Shift+P), go to node (Ctrl+P), every shortcut remappable | "Commands and shortcuts" |
| **Scene view** | Pick, move, rotate and scale with handles, snapping, grid, free camera, undo | "The scene view" |
| **Inspector** | Every value of what you picked, with a tooltip, a unit, undo and a reset arrow | "The inspector" |
| **Building a level** | Drop models from the asset browser, duplicate, group, drop to surface | "Building a level" |
| **Prefabs, interactions, surfaces** | Reusable chunks, things the player can use, what a surface does and sounds like | "Prefabs", "Interactions", "Surfaces" |
| **World Blueprint** | Plan a world as data and see it built | "World Blueprint" |
| **Dependencies** | The dependency graph of a generated place | "Dependencies" |
| **Node graph and events graph** | Logic as boxes, the same bindings Lua uses | "The node graph view" |
| **Animation and State Machine** | Live clips, layers, blend, states and transitions | "The Animation and State Machine panels" |
| **Clip viewer** | Bones drawn, notes on frames, bone fixes and joint limits | "The clip viewer" |
| **Lighting** | Moods, sky, sun, clock, weather, lights, bounce light | "The Lighting panel" |
| **Effects, sounds, scripts** | Edit them in place | "Effects, sounds, scripts and events" |
| **UI tab** | Edit RML screens | "The UI tab" |
| **Code tab** | Opens and highlights JSON, Lua, RML, RCSS, C++, YAML and Markdown; autocomplete and hover from the API index; errors in Problems; Markdown preview for task lists and game ideas | "Code" (task 222) |
| **Problems and Output** | Every error and warning of the running game, with file and line; strict mode, pause on error | "Problems and Output" |
| **Panels and layouts** | Dock, save and reset layouts | "Panels and layouts" |

## From Lua

The `editor` table does the same edits from a script, with undo: `editor.add`, `place`, `light`, `look`, `save`, `undo`,
`redo`, `select`, `makePrefab`, ... ([editor API](../reference/lua-api.md)). This is how an agent can build a level.

## Not built yet

- New project from a template inside the editor, and the examples page (the Projects page lists and opens projects; `./kke new NAME` makes one).
- Cloth and hair, and crowd editors (phase 3 leftovers).
- clangd and lua-language-server over LSP for the Code tab (phase 4).

What is done and what is next, per feature, is in the task list (section "Editor") and on the showcase page, with screenshots.
