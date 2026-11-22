# The editor

The editor runs **inside the game**: you play, and the editor opens on top of the running game (F2). One program,
no separate tool to install. Everything the editor does is a command with an id, a tooltip and (often) a shortcut.
The full reference is [EDITOR.md](../EDITOR.md); this page is the map.

Start it: `cd build/bin && ./kke editor` (or press **F2** in any developer build, or `KKE_EDITOR=1`). It opens on the
**Projects** page: every demo and game; double-click one to open it ([EDITOR.md](../EDITOR.md) "The Projects page").

## Views: one place per job

The editor is split into **views**, like Godot's 2D / 3D / Script or VS Code's activity bar. The icons down the
left edge switch between them. Each view shows only its own side bar, its own middle and its own bottom tabs, so
nothing that belongs to another job is in the way. Problems, Output and the Lua console are there in every view.

| View | Left side bar | Middle | Bottom tabs (besides Problems and Output) | Opens by itself when you... |
|---|---|---|---|---|
| **Scene** (3D) | Scene tree, Files, Search, Systems, Assets (the small icons on top pick one) | The running game: pick, move, fly | Lighting, Levels of detail, Ragdolls, Demo settings, the game's own panels | press F2, pick something, open Lighting, LOD or Ragdolls |
| **Code** | Files, Search | The open files as tabs across the top; the text in colour while you type, line numbers, underlines, completion under the cursor | Problems (this file's counts and the cursor's line are in the status bar), the Lua console | double-click a script, `game.json`, a `.rml`, `.md` ...; click a problem |
| **Graph** | The diagrams: Node Graph, Events, Dependencies, World Blueprint | The picked one, full size (tabs on top switch) | | open a graph file, an events, dependencies or World Blueprint command |
| **Procedural** | The generators: Wave Function Collapse, Voxels, Kit | The picked one, full size | | run a generator command |
| **Animation** | Scene tree, Assets | The game, to watch the character | Animation, State Machine, Clip Viewer, the game's own panels | open an Animation, State Machine or Clip Viewer command |
| **Assets** | Assets, Files | The game: drag an asset in to place it | | |
| **UI** | Files | The UI editor on a real screen shape | | open the UI tab, Ctrl+Shift+U |

Clicking the view you are in again hides or shows its side bar (Ctrl+B does too). The inspector is on the right in
Scene, Animation, Assets and UI. Welcome and Settings (bottom left) open over the view as a tab; closing it goes back.
You can still drag tabs where you like; Layout > Save keeps it, per name. A new tool belongs to one view (or a few):
it is listed once in `engine/src/modules/EditorViews.cpp` (see "For tool authors" below).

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
| **Terrain panel** | Raise, lower, smooth, flatten, paint a ground layer or cut a hole with a brush; one stroke is one undo step; Save writes `terrain_editor.kkterrain`; try it with `./kke game biomes` | "The Terrain panel" |
| **Cloth** | Every cloth live: state, clipping, fabric sliders with undo, saved per cloth | "The Cloth panel" |
| **Hair** | Every hair live: stiffness, damping, wind and volume with a wind test, saved per hair | "The Hair panel" |
| **Crowd** | Every AI world and navmesh crowd live: agents, paths, places, and the picked agent's needs and moods as graphs | "The Crowd panel" |
| **Zones** | Every trigger area live: drawn in the scene view, size and place edited while the game runs, saved by name in `zones.json` | "The Zones panel" |
| **Things** | Every thing and its parts (model, light, trigger area, body, state, your own kinds), edited from the parts' descriptions; add and remove parts while the game runs; find things by their parts; saved in `things.json` | "The Things panel" |
| **Level** | Block out a level in a top, front, side and 3D view with grid snapping; a problems list finds leaks and missing things; imports a TrenchBroom `.map`; saved as `levels/<name>.level.json` | "The Level panel" |
| **Wires** | Join one thing's output to another's input (a button to a door) with a delay, test-fire it, see the Lua it means; drawn as lines in the scene view, saved in the scene file | "The Wires panel" |
| **Docs** | F1 on a name in the Code view or a block in the Node Graph view opens the API docs: signature, parameters, example, the engine source and the cookbook recipes that use it; a Recipes list by chapter | "The Docs panel" |
| **Lighting** | Moods, sky, sun, clock, weather, lights, bounce light | "The Lighting panel" |
| **Effects, sounds, scripts** | Edit them in place | "Effects, sounds, scripts and events" |
| **UI tab** | Edit RML screens | "The UI tab" |
| **Code tab** | Opens and highlights JSON, Lua, RML, RCSS, C++, YAML and Markdown; autocomplete and hover from the API index (with clangd and lua-language-server when installed: problems as you type, hover docs, C++ names); errors in Problems; Markdown preview for task lists and game ideas | "Code" (task 222) |
| **Problems and Output** | Every error and warning of the running game, with file and line; strict mode, pause on error | "Problems and Output" |
| **Panels and layouts** | Dock, save and reset layouts | "Panels and layouts" |

## For tool authors: putting a panel in a view

- Give the panel's window an id in `engine/src/modules/EditorWindows.h` (`kTerrain = "###Terrain"`).
- Add one row to `kWindows` in `engine/src/modules/EditorViews.cpp`: the id, which views show it (`bit(V::Scene)`),
  whether it is a **middle tool** (drawn full size in the middle, listed in that view's side bar and its strip, like
  the graphs) or a **bottom tab**, its icon, name and one-line tip, its draw function and its open flag
  (`&E::terrainPanel, &E::m_showTerrain`). Don't call the panel from `renderUi()` yourself: the view draws it.
- The panel calls `ImGui::Begin(title + kTerrain, &m_showTerrain)` as before. A middle tool is docked into the
  middle just before it is drawn, without a tab bar, so it fills the middle as one surface.
- Open it from context with `openView(Workspace::Graph, editor_windows::kTerrain)`: the view switches and shows it.

## From Lua

The `editor` table does the same edits from a script, with undo: `editor.add`, `place`, `light`, `look`, `save`, `undo`,
`redo`, `select`, `makePrefab`, ... ([editor API](../reference/lua-api.md)). This is how an agent can build a level.

## Not built yet

- An examples page inside the editor (the cookbook is in the manual; the Projects page lists, opens and makes projects).

What is done and what is next, per feature, is in the task list (section "Editor") and on the showcase page, with screenshots.
