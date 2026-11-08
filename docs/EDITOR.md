# The live editor

KKE's editor runs inside the game. You open a project by playing it, and
the editor opens on top of the running game. The plan is in
[plans/backends-and-editor.md](plans/backends-and-editor.md) "The editor".
This page covers what works today.

## Opening it

Press **F2** in any developer build, or start the game with
`KKE_EDITOR=1`. Shipping builds leave the editor out, along with the
other developer panels.

## The shell (phase 1)

The editor is laid out like VS Code, with a Godot-style scene tree. Each
part has a tooltip that says what it is and its shortcut.

```
 menu bar: File Edit View Run Help | undo redo save | pause step | command centre | layout toggles
 ┌──┬────────────┬──────────────────────────────────┬─────────────┐
 │A │ side bar   │ tabs: Scene  Welcome  Settings  Code            │
 │c │ (Scene     │ toolbar: tools, axes, snap, grid, camera, input │
 │t │  tree,     │                                  │ Inspector   │
 │i │  Files,    │  the running game, in its own    │             │
 │  │            │  view (the scene view)           │             │
 │v │  Search,   │                                  │             │
 │i │  Systems)  ├──────────────────────────────────┤             │
 │t │            │ panel: Problems  Output  module panels          │
 │y │            │                                  │             │
 └──┴────────────┴──────────────────────────────────┴─────────────┘
 status bar: errors  warnings  strict  pause-on-error  running | selection | frame ms vs budget  fps  renderer  game
```

- **Activity bar** (far left) picks the side bar's view:
  - **Scene** shows the scene tree. The root is named after the game,
    with one node per kind: the camera, the look, lights, models,
    physics bodies, probes and portals, and modules. Rows have
    coloured icons and guide lines. Script-placed models have an eye
    toggle. Right-click a row for its menu; duplicate and delete are
    greyed until phase 3.
  - **Files** shows the game's folder.
  - **Search** searches scene nodes, files and commands at once.
  - **Systems** lists the game's modules. The eye toggle shows or
    hides a module's own panel, and a badge counts its problems.
  - **Welcome** and **Settings** sit at the bottom.
- **Tabs** in the middle:
  - **Scene** shows the game in its own view, with the scene toolbar
    (see [The scene view](#the-scene-view-phase-2)).
  - **Welcome** has start links, the parts of the layout, the
    shortcuts and the next phases.
  - **Settings** holds the editor's settings (see below).
  - **Code** holds the plan for the console and code editor (phase 4).
- **Inspector** (right) shows every value of what you picked, in
  sections, and edits them (see [The inspector](#the-inspector-phase-2)).
- **Panel** (bottom) holds Problems and Output, tabbed with every
  module's developer panel.
- **Status bar** (bottom edge):
  - errors and warnings: click to open Problems;
  - strict mode and pause on error: click to toggle them;
  - whether the game is running or paused;
  - the selection;
  - the frame time against the budget: green up to 80% of it, amber
    up to the budget, red over it;
  - fps, the renderer (Vulkan or OpenGL) and the game.

### Commands and shortcuts

Everything the editor does is a command with an id, a title, a tooltip
and sometimes a shortcut. The **command palette** (Ctrl+Shift+P, or
click the command centre in the menu bar) finds commands by fuzzy match.
Without the `>`, Ctrl+P jumps to a scene node by name.

| Shortcut | Command | Id |
|---|---|---|
| Ctrl+Shift+P | Command palette | `palette.open` |
| Ctrl+P | Go to a scene node | `palette.goto` |
| Ctrl+Shift+E | Scene tree in the side bar | `view.scene` |
| Ctrl+Shift+F | Search in the side bar | `view.search` |
| Ctrl+B | Show or hide the side bar | `view.sideBar` |
| Ctrl+Alt+B | Show or hide the inspector | `view.inspector` |
| Ctrl+J | Show or hide the bottom panel | `view.panel` |
| Ctrl+Shift+M | Problems | `view.problems` |
| Ctrl+Shift+U | Output | `view.output` |
| Ctrl+` | Lua console (the Scripts panel) | `view.console` |
| Ctrl+, | Settings tab | `view.settings` |
| Ctrl+Z, Ctrl+Y | Undo, redo | `edit.undo`, `edit.redo` |
| Ctrl+S | Save the edits (in the Node Graph tab: the graph) | `file.save` |
| F2 | Close the editor | `editor.close` |
| Q / W / E / R | Select, move, rotate, scale tool (mouse over the scene) | `scene.select`, `scene.move`, `scene.rotate`, `scene.scale` |
| T | Local or world axes | `scene.local` |
| F | Frame the selection | `scene.frame` |
| Ctrl+G | Game input on or off | `scene.gameInput` |

Other ids include `view.files`, `view.systems`, `view.welcome`, `view.code`, `view.sceneTab`,
`view.graph`, `view.animation`, `view.machine`, `view.tallPanel`, `graph.new`, `graph.save`, `graph.example.bat`, `graph.example.door`,
`view.modulePanels`, `layout.reset`, `run.toggle`,
`run.step`, `problems.clear`, `problems.strict`,
`problems.pauseOnError`, `output.clear`, `scene.snap`, `scene.grid` and
`scene.freeCamera`.

`KKE_EDITOR_RUN=view.settings,view.files` runs commands once, a few
frames after the editor opens. An unknown id logs a warning.
`KKE_EDITOR_SELECT=Sun` picks the first tree row whose name contains the
text. `KKE_EDITOR_TOOL=rotate` starts with that tool, `KKE_EDITOR_FREECAM=1`
with the free camera, and `KKE_EDITOR_FRAME=1` frames the selection with
it. `KKE_EDITOR_GRAPH` opens the Node Graph tab with a graph file, an
example's block id (`bat`, `door`) or `new`. `KKE_EDITOR_ANIM` and
`KKE_EDITOR_MACHINE` show a player or state machine by name, and
`KKE_EDITOR_TALL=1` makes the bottom panel taller. Screenshots and tests use these.

### Problems and Output

The log keeps the last 4000 messages and the last 500 problems
(`kke/Log.h`: `entriesSince`, `problems`, `problemCounts`). It counts a
problem as any warning or error.

- **Problems** lists each problem once, with a count. The same level,
  module and text count as one problem.
  - When the message names a place, like `level.lua:12:`, it shows in
    the Where column.
  - You can filter by text, show or hide errors and warnings, pick a
    module, copy the list or clear it.
  - The **Source** column says who found the problem. In phase 1 that is
    always `log`. Later phases add `lua-check` and `lua-runtime` from the
    Lua checker, `node-graph` from the graph checker, and `cpp` from
    clangd. They all use the same `kke::Diagnostic` shape, with codes
    such as L113 or R001.
- **Strict mode** makes warnings count as errors. Zero warnings is the
  rule. The status bar turns red on any problem.
- **Pause on error** pauses the game when a new error comes in, or a new
  warning in strict mode, so you can look at it.
- **Output** shows the log with a channel per module, a lowest level,
  a filter, wrap and follow. Code-like text is in Fira Code, coloured by
  level.

### Settings

Settings are kept in your settings folder at
`KreativeKompas/editor/prefs.json`, so every game shares them:

- the text face: Inter (the default, made for screens), Fira Code or
  Noto Sans; it applies at the next start;
- strict mode and pause on error;
- the frame budget (16.7 ms is 60 fps; there are buttons for 30, 60,
  120 and 144);
- which parts are shown and the side bar's view;
- the scene view: whether the game has its own view, the grid,
  snapping and its steps (metres, degrees, scale), the free camera's
  speed.

### Colours

The kk theme is the base. Colour carries meaning, so the same colour
means the same thing everywhere:

| Meaning | Colour |
|---|---|
| Error, over budget | Bad (red) |
| Warning, near budget | Warn (amber) |
| Fine, under budget | Good (green) |
| Information, search | Info (blue) |
| Camera, systems | Magenta |
| The look, sky | Cyan |
| Lights, files, icons with no other meaning | Orange |
| Models | Periwinkle |
| Physics bodies | Teal |
| Probes, portals | Lime |
| Modules, layout toggles | Slate |
| Highlights, tools to come | Lilac |

Icons take their colour from `ui::pushIconTint` and `ui::popIconTint`,
and disabled icons fade.

### Phases

1. **The shell** (this page): the layout, the tree, tabs, Problems,
   Output, the palette, settings, the status bar.
2. **The scene view and the inspector** (done, below):
   - the game in its own view, so the panels no longer cover it;
   - click to pick, then move, rotate and scale with handles, snapping
     and undo; a grid; a free camera;
   - every value of the selection in the inspector, each with a tooltip,
     a unit, undo and a reset arrow.
3. **System editors** (under way), each with its own look check:
   - the node graph view, with nodes and pins marked by the graph
     checker (done, below);
   - animation and state machines: the live Animation and State
     Machine panels (done, below), then a clip viewer (the clips a
     project uses, bones drawn, frame marks, bone fixes and limits);
   - lighting, weather and sky;
   - cloth and hair, then crowds.
4. **Console and code editor**:
   - Lua and C++ with highlighting from the Lua checker's tokens;
   - autocomplete and hover docs from the API index;
   - squiggles, gutter marks and fixes from the Lua checker;
   - clangd and lua-language-server over LSP.
5. **Launcher**: new project from a template, and the examples page.

Known limits:

- A new text face applies at the next start.
- The game reads mouse positions in window pixels: a game that aims with
  the mouse under the editor should take away the game area's corner
  (`Application::gameArea()`). Clicks only reach it with Game input on.
- The OpenGL tier still draws the game over the whole window.
- Picking uses each thing's box, not its triangles: in a cluttered spot,
  click again from another side or pick in the scene tree.
- The grid is drawn over the picture (no depth), so it shows through hills.

## The scene view (phase 2)

The game draws in the middle only, at that size, so the panels never
cover it (Settings: "Game in its own view" turns this off). The game's
own UI stays inside the view too.

While the editor is open the mouse over the scene view is the editor's
(**Edit**). **Game input** (Ctrl+G, the keyboard button on the toolbar)
hands the mouse and keys over the view to the game, to play it; the
tools wait. Panels floating over the view keep their own clicks.

| Do | How |
|---|---|
| Pick | Click it. Lights show as bulb icons: click the bulb. Click empty space to clear. What a click would pick is outlined faintly under the mouse; the selection is outlined in orange. |
| Select tool | **Q**: picks only, no handles. |
| Move | **W**: drag an arrow along its axis, or a square across its plane. |
| Rotate | **E**: drag a ring. Models a script placed turn about the up axis only (scripts place them upright). The sun shows rings in front of the camera with a line the way its light goes: turning them changes the mood's sun From and Height. |
| Scale | **R**: drag an axis, or the middle for all three. |
| Local or world axes | **T**, or the globe button. Scale is always local. |
| Snap | The magnet button; the arrow next to it sets the steps (0.5 m, 15 degrees, 0.1 by default). Holding **Ctrl** while dragging does the opposite of the button. |
| Grid | The grid button: lines on the ground (y = 0) every metre, every 10 m from 50 m up, every 100 m from 500 m. The x axis is red, z blue. |
| Fly | Hold the **right mouse button** over the view: the mouse looks, **W A S D** move, **Q** down, **E** up, **Shift** four times faster, the wheel changes the speed (shown bottom left). This turns on the free camera. |
| Free camera | The camera button: the view draws from the editor's own camera. The game's camera stays where the game put it (the Camera row in the tree edits the game's). The wheel moves in and out, the middle button drags the view. |
| Frame | **F**, or the target button: the free camera flies to the selection so it fills the view. |

The tool keys work while the mouse is over the view and no text box has
the keyboard; with any modifier held they go to the menus instead. While
you fly, W A S D Q E move the camera and the player doesn't hear them.

What the handles move, and where it goes:

| Selection | Handles | Kept by Save |
|---|---|---|
| A model a script placed | move, turn about up, scale | yes, as the inspector's edits (`editor_placed.json`) |
| A model C++ code placed | move, rotate, scale | no (live only) |
| A point light | move | a script's light: yes; others live only |
| The sun | rotate | yes, with the mood |
| A physics body | move, rotate | no (live only; the code that made it makes it again) |

Each drag is one undo step ("crate.glb #3: move"). The free camera
draws from after the game's updates, paused or running, so gameplay code
never sees it (`Application::setCameraOverride`).

## The node graph view (phase 3)

The **Node Graph** tab in the middle shows a node graph (kke/NodeGraph.h):
the same graphs play-to-make builds, as blocks and wires. An event node
starts a chain, steps run along the white flow wires, and values go
along the coloured ones into the pins that need them. The game runs the
Lua the graph becomes.

Where graphs come from (the picker at the top left):

- **New graph**: an empty one.
- **Examples**: the palette's own blocks (the bat, the door, the animals),
  to look at and learn from.
- **In this game**: every `*.graph.json`, every scene with a graph
  (`*.scene.json`/`.yml`: the level's graph, each recipe, each thing's
  own graph) and every palette block file with a recipe (`blocks/*.json`)
  in the game's folder. A file with several graphs lists them all.
- The **Files** view: double-click such a file, or right-click it and
  pick **Open in Node Graph**.

**Save** (Ctrl+S in this tab) writes a `.graph.json` back to its file.
Anything else (an example, a recipe in a scene or block file) is saved
as a copy in the game's `graphs/` folder; the file it came from stays as
it was.

| Do | How |
|---|---|
| Pan | Drag with the right or middle mouse button. |
| Zoom | The wheel, around the mouse (25% to 250%). |
| Frame | **F**, or the frame button: fits the picked nodes, or all of them. |
| Pick | Click a node. Shift or Ctrl adds or takes away; drag on empty canvas for a box; Ctrl+A picks all. |
| Move | Drag a node (all the picked ones move). One undo step per drag. |
| Wire | Drag from a pin to another. An output fits an input of the same kind: flow to flow, a value to a value input of a type that takes it. Pins that can't take the wire fade while it hangs from the mouse. |
| Re-wire | Drag a wired input away: the wire comes off it and hangs from its output again. Let go on another pin, or on nothing to take it off. **Ctrl**-drag starts a second wire instead. |
| Wire to a new node | Let a wire go on empty canvas: the node search opens, showing only the nodes that can take it, and the new node comes wired. |
| Add | **Space** (or Tab, or right-click on empty canvas, or the + button): the node search. Type part of a name, a section or a function (`play.sound`); arrows and Enter pick. The graph's own variables and blocks are in it too. |
| Type a value | Click the box next to an input pin: a value in the pin's type (`3`, `wood`, `1 0 2`, `yes`). Empty means the pin's default, shown faded. In a recipe or a thing's own graph a thing pin left empty is `me`. |
| Remove a wire | **Alt+click** it, or right-click it. |
| Delete | **Del** (or Backspace) deletes the picked nodes and their wires. |
| Duplicate | **Ctrl+D**: the picked nodes and the wires between them (events are left out). |
| Make a block | Pick several nodes, right-click, **Make a Block**: they go inside a block of your own. Double-click a block to open it; **Backspace** or the Back button returns. |

Colours say what a node and a pin are, the same as the play-to-make
editor: events green, steps blue, flow (If, Repeat) orange, values grey,
your own blocks periwinkle, variables magenta. Pins: flow white
triangles, a thing orange, a number lime, text magenta, a point or
direction blue, yes/no red, a block id cyan, a sound teal. A filled pin
is wired, a hollow one is not.

**The checker.** Every change compiles the graph and runs the graph
checker and the Lua checker over it (kke/LuaCheck.h
`checkCompiledGraph`). Each finding sits on the node it is about:

- the node's border turns red (error) or amber (warning), with an icon
  at the end of its title that lists them when you rest the mouse on it;
- a pin with a finding gets a ring;
- a node this build doesn't know is drawn red and keeps its wires, so a
  graph from a newer build loses nothing;
- hints (a node not wired to an event yet) show a faded bulb and don't
  count;
- the list under the canvas has every finding with its code (G001...,
  docs/LUA_CHECK.md); click one to go to its node;
- the verdict at the top right: "No problems", or the counts. Strict
  mode (Settings) counts warnings as errors.

**Show Lua** opens the Lua the graph becomes beside it, highlighted with
the Lua checker's tokens. Rest the mouse on a line to light up the node
it came from; click it to pick that node. A line the checker found
something in has a mark in the gutter.

**The inspector** shows the picked node while this tab is open: what it
is and does, the Lua function it calls, its inputs (typed values can be
edited there too, or the node a wire comes from: click it to go there),
its outputs and what they feed, and the checker's findings on it. With
no node picked it shows the graph: its file, how it runs (a block's
recipe runs for every one placed; a thing's graph for that thing), and
how many nodes, wires, blocks and variables it has.

The layout, hit testing, the canvas and reading graphs from files are in
`kke/EditorGraph.h`, tested in `tests/test_editor_graph.cpp`;
`EditorGraphUi.cpp` draws them.

Known limits of the graph view:

- Variables and your own blocks' pins are edited in play-to-make for
  now (the view shows and uses them).
- Watching values flow along the wires while the game runs (the
  compiler's `trace` and `watch`) comes later.
- A recipe in a scene or block file saves as a copy; writing it back
  into that file comes with the scene editor.

## The Animation and State Machine panels (phase 3)

Two panels in the bottom panel (View > Animation, View > State Machine,
or the command palette), so the game stays in view above them while
they show what drives it. **Taller panel** (the square at the top right
of each, or *Toggle Taller Bottom Panel*) makes the bottom panel about
half the window.

### Animation

The picker lists every animation player there is now:

- the ones a game names (the starter game's body is **Player**): a game
  that owns an `AnimPlayer` adds it with `kke::watch::add` or a
  `kke::watch::Scope` member (`kke/LiveWatch.h`);
- every model a script animates (`anim.play`, `anim.mixer`), by its file
  and instance. Picking such a model in the scene tree shows its player.

The table on the left has one block per layer (its weight bar can be
dragged), the layer's states under it, and a mixer's children under the
mixer:

| Column | What it shows |
|---|---|
| State | The kind by icon and colour (clip blue, 1D mixer lime, 2D mixer cyan, manual mixer teal, custom periwinkle), the layer's current state marked green |
| Weight | Its weight on the layer; while it fades, a tick where it is going (blue up, yellow down). A mixer's child shows its share of the mix |
| Time | Where it is through its clip, pink marks for its events (rest the mouse on one for its name) |
| Speed | Its own speed; *held* when the game sets its time itself (vaults, climbs) |

*Ready, not played yet* lists the states the game made that no layer
has played (a jump, a fall, the climb clips): what it can switch to.

Click a state: the inspector shows its clip, weight, how much of it is in
the pose, time, speed (editable), loop, pause and restart.
Double-click (or right-click, *Play*) fades it in.

On the right:

- **Mixer**: the picked mixer (or the base layer's, when it is one) on
  its axis, each clip at its threshold with a bar for its share now and
  the parameter as an orange mark; a 2D mixer as a plane of dots. Drag
  the mark to move the parameter. A game that sets it every frame (the
  starter game's ground speed) takes it back when you let go.
- **Parameters**: the player's named parameters (`anim.set`), editable.
- **Events**: the events it fired, newest first, with how long ago.
- **Clips**: every clip of its set, filtered by words, with a Play
  button. A game that picks its clip every frame (the starter game's
  body) plays its own back at once.

**Freeze** puts the player's speed to 0 while the game runs on: the pose
holds, and dragging a state's time bar scrubs it. Off gives the speed
back. The speed slider plays the whole player slower or faster (0.25 to
watch a blend). Both are live only, never saved.

### State Machine

The picker lists every state machine scripts made (`fsm.create`, by its
definition's name, id and script) and the ones a game names
(`kke::watch::add`). The machine is drawn as boxes:

- a compound state holds its children (its title band on top, **H** or
  **H\*** for its history); a parallel state holds its regions side by
  side with dashed lines between;
- a white dot and arrow marks where a compound state (and the machine)
  starts;
- the active states are green, with how long the active leaf has been
  in it and the clip it plays.

Arrows are its transitions, labelled with what they wait for:
`arrived` (an event, blue), `when playerNear` (a condition, orange),
`after 3 s` (time, teal), `push: stun` and `back: after 1.5 s`
(magenta; dashed for Go back). `*` over a box is a transition from any
state. An arrow that would cross another box bends around it. The arrows
an active state can take now are bright, the others faded, and one that
just fired flashes green.

Wheel zooms, right or middle drag pans, **F** fits. Click a state or an
arrow: the inspector shows it (path, kind, start child, history, clip,
tags, its transitions out; or an arrow's from, to and what it waits
for). Double-click a state (or right-click, *Go to this state*) puts
the machine there, as `fsm.go` would: its enter and exit functions run.

On the right, **Send an event** has a button per event the machine
knows; the ones an active state listens to are lit. **Blackboard**
shows its values.

`KKE_EDITOR_ANIM=Player` and `KKE_EDITOR_MACHINE=guard` open the panel
with the first player or machine whose name has that in it, as soon as
it exists; `KKE_EDITOR_TALL=1` starts with the taller panel.

The rows, the mixer axis and plane, the event log, the box layout, the
arrows and the transition labels are in `kke/EditorAnim.h` and
`kke/EditorMachine.h`, tested in `tests/test_editor_anim.cpp` and
`tests/test_editor_machine.cpp`; `EditorAnimUi.cpp` and
`EditorMachineUi.cpp` draw them.

Known limits:

- They watch and drive what runs; editing a definition (adding a state,
  moving an arrow) is done in its script for now.
- Preview of a clip on a character the game animates every frame is
  taken back by the game at once; Freeze plus scrubbing works on any.
- The clip viewer (bones drawn, frame marks, bone fixes and limits, the
  clips a project uses) is the next step.

## The inspector (phase 2)

The inspector lists every value of the selection, grouped in sections
the way Godot does (Transform, Light, Shadows, Fog...). Each row has:

- a tooltip with what it is, its unit and where a change goes ("Saved
  with the mood", "Live only: not saved"), or why it can't be changed;
- an icon for what kind of value it is (a number, an angle, a position,
  a direction, a list, words; a colour's icon is drawn in that colour);
- a widget for its kind: a check box, a number (drag it, or double-click
  to type), three numbers with red, green and blue bars for x, y and z,
  a colour as red, green and blue numbers with the same bars and a swatch
  that opens the picker, or a list. Read-only positions and directions
  show the same bars;
- a reset arrow when it differs from where it started (for the mood: the
  mood file's value);
- one undo step per drag ("Sun: Height").

| Selection | Sections |
|---|---|
| Camera | position, looks at, field of view, near, far, distance |
| Mood | name and file, exposure, tone curve, ambient, sun, fill light, fog, colour grade |
| Sun / fill light | from, height, colour, strength; shadows; which way the light goes |
| Light | on, position or direction, colour, strength, range, point shadows |
| Model | position, turn or rotation, scale, tint, shown; file, size, copy |
| Physics body | how it moves, centre, half size, velocity, spin, mass (read only) |
| Probes, portal, module | what each has; module: panel shown, start order, needs |

The values come from one list of properties per kind
(`EditorModule::props`, kke/EditorProps.h), with what it means, its unit
and range: the same list feeds the inspector, the text dump (`inspect`)
and the tests.


## Edits and saving

Every edit is one undo step: **Ctrl+Z** undoes, **Ctrl+Y** (or
Ctrl+Shift+Z) redoes, and the arrows in the menu bar do the same and say
what they would undo. **Ctrl+S** (or the disk) saves; an orange dot means
there is something unsaved.

| What | Edits | Kept by Save |
|---|---|---|
| Models a script placed (`models.spawn`) | position, turn, scale, tint, visible | yes: `editor_placed.json` in the scripts folder |
| Lights a script placed (`light.point`) | position, colour, intensity, range | yes: `editor_placed.json`, as `level.lua light#2` |
| The sun and fill light | in the look (they are the mood's) | with the mood |
| Lights C++ code set | colour, intensity, direction or position, range | no (live only) |
| Camera | position, looks at, field of view, near, far | not yet (live only) |
| Models C++ code placed | position, rotation, scale, tint, visible | no (live only) |
| Physics bodies | where they are and how they turn (scene view handles) | no (live only) |
| Look (the mood) | exposure, sun direction and height, sunlight, fill light, fog | yes: the mood, into the game's `moods/` folder |

A placed model is known by its script and the how-manyth `models.spawn`
of that script it is (`level.lua#3`). Scripts run the same way every
time, so the next run finds the same model and puts it where you left it.
That wins over the numbers in the script. The file sits next to the
scripts, so a game's build copies it and a shipped game keeps your edits.
Change a script so its models spawn in a different order and the edits
follow the order; delete the line in `editor_placed.json` to let the
script's numbers count again.

An edited mood is saved as the game's own copy, `<game>/moods/<name>.yaml`:
the engine's file is copied with only the edited values changed (its
comments and every other field stay), and a game's own mood is found
before the engine's of the same name. The engine's moods are never
written.

The same from Lua (the console, or a test):

```lua
local key = editor.place(inst, { pos = Vec(0, 0, -3), yaw = 90, tint = Vec(1, 0.4, 0.2) })  -- "game.lua#2"
editor.light(slot, { pos = Vec(3, 4, 1), color = Vec(1, 0.5, 0.2), intensity = 5, range = 6 })  -- "game.lua light#2"
editor.look{ exposure = 1.2, sunFrom = 200, sunHeight = 30, sun = 3, fill = 0.2, fog = 0.002 }
editor.undo(); editor.redo(); editor.dirty()
local ok, what = editor.save()
editor.open(true)
```

## Panels and layouts

Every panel docks:

- Drag a panel's tab onto another panel to tab them together.
- Drag it onto a screen edge to split the screen.
- The middle of the screen stays the game, and clicks there reach the
  game.

The first time the editor opens, it sets up the default layout:

- the side bar on the left;
- the inspector on the right;
- Problems, Output and the other developer panels tabbed along the
  bottom.

To get the default layout back, use View > Layout > Reset, or the
`layout.reset` command.

The layout on screen is kept in `imgui.ini` next to the game. Layouts you
name go in your settings folder under `KreativeKompas/editor-layouts/`,
so every game can use them.


## Look, icons and tooltips (kke/EditorUi.h)

The developer UI uses the kk theme, with the colours for meaning listed
under "Colours" above:

- night and plum panels;
- violet fills with white text;
- lilac for small highlights (check marks, sliders, the selected tab's
  line);
- orange for icons only, never for text.

Text is Inter by default (Settings > Text face), with Noto Sans filling
in the scripts Inter lacks. Code and values are Fira Code. There are four icon
sets, and every icon is named in `kke/EditorIcons.h` and
`kke/EditorIconsNerd.h`:

| Namespace | Set | Look up names at |
|---|---|---|
| `ui::icons::fa` | Font Awesome Free solid | fontawesome.com, Free, Solid |
| `ui::icons::far` | Font Awesome Free regular (outlines) | fontawesome.com, Free, Regular |
| `ui::icons::md` | Material Icons | fonts.google.com/icons |
| `ui::icons::nf` | Nerd Fonts symbols: file types, devicons, codicons, octicons, OS logos, powerline, weather | nerdfonts.com/cheat-sheet |

A name like `arrow-up` or `wb_sunny` becomes `ArrowUp` or `WbSunny`. For
example, `ui::icons::fa::Camera` or `ui::icons::nf::CodAdd`.

Every editor control takes an icon and a tooltip. In debug builds, a
control with no tooltip asserts.

```cpp
#include "kke/EditorIcons.h"
#include "kke/EditorUi.h"

namespace ui = kke::ui;
using namespace kke::ui::icons;

if (ui::button(fa::FloppyDisk, "Save", "Write the scene to its file.")) save();
ui::toggle(fa::Eye, "##shown", &shown, "Show or hide it.");
if (ui::treeNode(fa::Lightbulb, "Lights", true, "Every light in the scene.")) { /* rows */ ImGui::TreePop(); }
ImGui::Checkbox("Paused", &paused);
ui::tip("Stop the simulation; the game keeps drawing."); // after any plain ImGui control
```

The fonts are copied next to every game at build time. After updating a
font, run `tools/editor/gen_icons.py assets/fonts engine/include/kke`. The
licences are in `docs/DEPENDENCIES.md`: SIL OFL 1.1 for the fonts and
Apache 2.0 for Material Icons. Font Awesome's brand icons are left out
because they are trademarks.
