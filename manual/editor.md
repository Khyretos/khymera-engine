# The editor

The editor runs **inside the game**: you play, and the editor opens on top of the running game (F2). One program,
no separate tool to install. Everything the editor does is a command with an id, a tooltip and (often) a shortcut.
The full reference is [EDITOR.md](../EDITOR.md); this page is the map.

Start it: `cd build/bin && ./khy editor` (or press **F2** in any developer build, or `KHY_EDITOR=1`). It opens on the
**Projects** page: every demo and game; double-click one to open it ([EDITOR.md](../EDITOR.md) "The Projects page").

## What it looks like

Pictures from `tools/editor/overhaul_shots.sh` (1920x1080, white Monochrome icons, the showcase game). Only the
panels you open are on screen; the layout and the open panels come back as you left them.

| | |
|---|---|
| ![The scene view with a model picked: scene tree left, inspector right, every block a folding section](media/editor/scene-inspector.jpg) | ![The Graph view: its tools as tiles, the graph canvas in the middle](media/editor/graph-view.jpg) |
| Scene view, a model picked: the inspector's sections fold, Prefab and Interactions too | Graph view: tools as tiles, the canvas pans and zooms |
| ![The Sound Graph: node boxes on a canvas that zooms with the wheel, the sound and the picked node on the right](media/editor/sound-graph.jpg) | ![The Lighting panel: moods, sky dome, sun](media/editor/lighting.jpg) |
| Sound Graph: wheel zooms the canvas and its text; the wave strip drags taller | Lighting (View > Lighting): moods, the sky dome, the sun |
| ![The Effects panel: layers on the left, a layer's fields in sections on the right](media/editor/effects.jpg) | ![The Zones panel: the zone list beside the picked zone's name / value rows](media/editor/zones.jpg) |
| Effects: curves drag taller with the bar under them | Zones: list and detail side by side, names before values |
| ![The Projects page: every demo and game, what the picked one is made of, its notes](media/editor/projects.jpg) | ![Settings: font, theme, icons (Monochrome or Colourful), density, text size](media/editor/settings.jpg) |
| Projects: double-click to open | Settings: Monochrome or Colourful icons, Normal or Compact, text 80% to 200% |

How every panel is laid out (sections, name / value rows, wrapping, empty states): [editor-ui-guidelines.md](../editor-ui-guidelines.md).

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
| **Animation** | Its tools: Animation Studio, State Machine, Clip Viewer, Weapon Styles, Procedural animation | The picked tool, with the stage (the game, where the character moves) beside it; drag the line between them | Animation (layers, blends, events), Timeline | open an Animation Studio, State Machine, Clip Viewer or Weapon Styles command |
| **Assets** | (hidden: the browser is in the middle) | The Asset studio: every model to place on the left, the picked one big and turned with the mouse, how it loads, what is in the file, its materials, Place; the stage (the game) beside it | Asset (axes, grips, use of a placed copy), Materials | double-click a model in the scene, Show in Assets |
| **UI** | Files | The UI editor on a real screen shape | | open the UI tab, Ctrl+Shift+U |

Clicking the view you are in again hides or shows its side bar (Ctrl+B does too). The inspector is on the right in
Scene, Animation, Assets and UI. Welcome and Settings (bottom left) open over the view as a tab; closing it goes back.
You can still drag tabs where you like; Layout > Save keeps it, per name. A new tool belongs to one view (or a few):
it is listed once in `engine/src/modules/EditorViews.cpp` (see "For tool authors" below).

## What it can do

| Area | What you do | Where it is written |
|---|---|---|
| **Shell** | VS Code-like layout: activity bar, side bar (Scene, Search, Systems, Assets), the Project panel (the game's folder) under it, tabs, inspector, Problems and Output, status bar with frame time | EDITOR.md "The shell" |
| **Commands** | Command palette (Ctrl+Shift+P), go to node (Ctrl+P), every shortcut remappable | "Commands and shortcuts" |
| **Scene view** | Pick, move, rotate and scale with handles, snapping, grid, free camera, undo | "The scene view" |
| **Inspector** | Every value of what you picked, with a tooltip, a unit, undo and a reset arrow | "The inspector" |
| **Building a level** | Drop models from the asset browser, duplicate, group, drop to surface | "Building a level" |
| **Prefabs, interactions, surfaces** | Reusable chunks, things the player can use, what a surface does and sounds like | "Prefabs", "Interactions", "Surfaces" |
| **World Blueprint** | Plan a world as data and see it built | "World Blueprint" |
| **Dependencies** | The dependency graph of a generated place | "Dependencies" |
| **Node graph and events graph** | Logic as boxes, the same bindings Lua uses | "The node graph view" |
| **Animation and State Machine** | Live clips, layers, blend, states and transitions | "The Animation and State Machine panels" |
| **Saved state machines** | Edit `animation/*.fsm.json` as boxes: add states and arrows, drag from one state to another to link them (the event is named after the target), an arrow's **Only when** condition (a value is true or false, or compared with `==`, `<`, `>=` ...), tags per state; undo and Save | "Saved machines: edit and save (158-36)" |
| **Animation Studio** | Play any clip on a copy of your character, retargeted when it comes from another skeleton; clipping per frame; click a bone or a fix to fix it in the Clip Viewer; pose a rider on a vehicle, chair or box bone by bone | [Animation Studio](editor-animation-studio.md) |
| **Material Editor** | Every material with every value: a model's own (colour, metal, roughness, glow, maps) and what things are made of (weight, strength, breaking, dents, bullets); a preview ball, Save and Revert; the Shaders tab lists every shader's parameters and source | [Material Editor](editor-materials.md) |
| **Motion Recorder** | Record what the game's code does to a pose (feet on stairs, looking, reaching) and step through it slowly, with stretch and clipping graphs | [Motion Recorder](editor-motion-recorder.md) |
| **Source Control** | History with or without Git: restore points, changes in green and red, commit, branches, unsaved code kept | [Source Control](editor-source-control.md) |
| **Export** | File > Export Game: build for this PC, Linux, Windows, Android, pick the files by type, get a folder and an archive to send | [Export](editor-export.md) |
| **Clip viewer** | Bones drawn, notes on frames, bone fixes and joint limits | "The clip viewer" |
| **Matching tab** | For a character played by motion matching (`anim.match`): what each part of the cost adds, the path asked for against the picked frame's from above, the closest frames; read only | "The Matching tab (46d)", [MOTION_MATCHING.md](../MOTION_MATCHING.md) |
| **Terrain panel** | Raise, lower, smooth, flatten, paint a ground layer or cut a hole with a brush; one stroke is one undo step; Save writes `terrain_editor.kkterrain`; try it with `./khy game biomes` | "The Terrain panel" |
| **Cloth** | Every cloth live: state, clipping, fabric sliders with undo, saved per cloth | "The Cloth panel" |
| **Hair** | Every hair live: stiffness, damping, wind and volume with a wind test, saved per hair | "The Hair panel" |
| **Crowd** | Every AI world and navmesh crowd live: agents, paths, places, and the picked agent's needs and moods as graphs | "The Crowd panel" |
| **Zones** | Every trigger area live: drawn in the scene view, size and place edited while the game runs, saved by name in `zones.json` | "The Zones panel" |
| **Things** | Every thing and its parts (model, light, trigger area, body, state, your own kinds), edited from the parts' descriptions; add and remove parts while the game runs; find things by their parts; saved in `things.json` | "The Things panel" |
| **Level** | Block out a level in a top, front, side and 3D view with grid snapping; a problems list finds leaks and missing things; imports a TrenchBroom `.map`; saved as `levels/<name>.level.json` | "The Level panel" |
| **Level: cuts and bake (CSG)** | **Cut** makes a shape carve itself out of the brushes before it (doors, windows, tunnels); **Solid** shows the carved level in 3D; **Bake mesh** writes it as one model, `levels/<name>.obj`, hidden faces gone (`khy/Csg.h`, `blockout.bake` in Lua) | "The Level panel", [LEVEL.md](../LEVEL.md) "How the bake works" |
| **2D** | Paint the tilemaps scripts made (`twod.tilemap`, `twod.tiled`): paint, erase, fill, box, pick, with the atlas picture on each tile; solid and one-way tiles; lights and sprites moved; Tiled objects moved, added, deleted; static physics shapes (box, circle, polygon); saved in `tilemap_edits.json` and put back on the next run | "The 2D panel (task 67)" |
| **Auto-tile** | Rules as in LDtk: a 3x3 pattern around a cell (any, empty, not empty, a tile) gives the tile to show; Apply to layer paints the result; saved in `autotile_rules.json` (`khy/AutoTile.h`) | "The 2D panel", "Auto-tile rules" |
| **Wires** | Join one thing's output to another's input (a button to a door) with a delay, test-fire it, see the Lua it means; drawn as lines in the scene view, saved in the scene file | "The Wires panel" |
| **Docs** | F1 on a name in the Code view or a block in the Node Graph view opens the API docs: signature, parameters, example, the engine source and the cookbook recipes that use it; a Recipes list by chapter | "The Docs panel" |
| **Lighting** | Moods, sky, sun, clock, weather, lights, bounce light | "The Lighting panel" |
| **Effects** | A particle effect as data: layers (streams) on the left, every setting on the right in groups, colours and curves, the effect a particle spawns when it dies; each edit goes through the engine's loader, so a bad value is refused with its reason; Play, Keep going, undo; Save writes `editor_effects.json` | "The Effects panel (task 158-37)" |
| **Sound Graph** | A sound made of nodes (tones, noise, envelopes, filters, delay, distortion), heard as you change it, saved as `sounds/<name>.sound.json`; the same graph always gives the same sound | [SOUND_GRAPH.md](../SOUND_GRAPH.md) |
| **Levels of detail** | Which level each model draws at now, triangles saved, impostors; switches for levels, impostors, detail distance, busy scenes and the cross-fade | "Levels of detail (task 125)", [LOD.md](../LOD.md) |
| **Path traced** | A path-traced picture of the same scene, built up while the camera holds still, as ground truth to check the real-time light against; on and off to compare (task 68b) | "The Path traced panel (task 68b)", [PATH_TRACE.md](../PATH_TRACE.md) |
| **Material graphs** | New material graph in the Node Graph tab: patterns, colours and maths into one Material output; Show look beside it; Save bakes texture maps any model can wear (task 220b) | "Material graphs (task 220b)", [MATERIAL_GRAPH.md](../MATERIAL_GRAPH.md) |
| **Effects, sounds, scripts** | Edit them in place | "Effects, sounds, scripts and events" |
| **Live reload** | Lua scripts reload when saved; an `.rcss` saved in the Code view restyles the open pages and an `.rml` re-runs the scripts that show it; `editor_placed.json` and `things.json` reload when they change on disk. C++ does not reload yet (task 74b): rebuild and restart | "Sounds, videos, tables and live data files", [SCRIPTING.md](../SCRIPTING.md) |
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
- The panel calls `gui::begin(title + kTerrain, &m_showTerrain)` (`khy/Gui.h`; a panel never includes ImGui itself,
  `check_layer.py` fails if it does). A middle tool is docked into the middle just before it is drawn, without a tab
  bar, so it fills the middle as one surface.
- To show a picture in a panel: `gui::texture(texture)` gives a `gui::TextureId` for an engine `Texture` (or
  `gui::imageFile("path.png")` for an image file), then `gui::image(id, size, uvMin, uvMax)` draws it, or
  `DrawList::addImage` puts it anywhere on the panel (the 2D panel draws each tile's atlas cell this way). The id is 0
  where the renderer cannot show textures in panels; draw a plain colour then.
- Open it from context with `openView(Workspace::Graph, editor_windows::kTerrain)`: the view switches and shows it.

## From Lua

The `editor` table does the same edits from a script, with undo: `editor.add`, `place`, `light`, `look`, `save`, `undo`,
`redo`, `select`, `makePrefab`, ... ([editor API](../reference/lua-api.md)). This is how an agent can build a level.

## Not built yet

- An examples page inside the editor (the cookbook is in the manual; the Projects page lists, opens and makes projects).

What is done and what is next, per feature, is in the task list (section "Editor") and on the showcase page, with screenshots.
