# The live editor

Khymera's editor runs inside the game. You open a project by playing it, and
the editor opens on top of the running game. The plan is in
[plans/backends-and-editor.md](plans/backends-and-editor.md) "The editor".
This page covers what works today.

## Opening it

Press **F2** in any developer build, or start the game with
`KHY_EDITOR=1`. Shipping builds leave the editor out, along with the
other developer panels.

From a build, the shortest way is `./khy editor` in `build/bin`: it starts
`editor/khy_editor`, which is the showcase (`games/khy_demo`) under a
second name; a program started as `khy_editor` opens the editor at start
(games/showcase/src/main.cpp). On Windows, double-click
`editor\khy_editor.exe`.

### The start screen: the launcher

The editor on its own (the menu entry, the desktop icon, `bin/editor/khy_editor`,
`./khy editor` with no name) is a small program that runs no game: it opens on the **launcher**, as Godot's Project
Manager and VS Code's Welcome page do. No account, no graphics choices: the
platform and the renderer are found by themselves.

- **Your projects** (left): **Recent**, the games you opened, the last one
  first; **All projects**; then your **project folders**, each with how many
  games are in it. **Add a folder...** adds a folder where your games live:
  every game inside it shows, now and every time. Right-click a folder to
  show it in the file manager or take it off the list (nothing is deleted).
  At first the list holds *Kreative Kompas Projects* (in Documents on Windows
  and macOS, in your home folder on Linux) and, next to the engine's source,
  its games and demos.
- **Cards** (middle): one per game, with its icon, its name in bold, what it
  is as a word on a coloured label (*Game*, *Lua game*, *Demo*, *Library*,
  *Not built*) and when you opened it last. A search box and **Sort** (last
  opened, or name). Click a card to pick it, double-click (or **Enter**) to
  open it.
- **The picked game** (right): its icon, name and description, **Open**,
  **Build**, show its folder, **Remove from the list** (its files stay), its
  folder and when it was opened, and its **Properties**: name, description and
  **icon** (any square `.png` or `.jpg`; it is copied into the game's folder
  and named in `game.json` as `"icon"`). A new game has the Khymera
  mark until you pick one.
- **New project** (top right): type a name (*My Space Game*), pick the project
  folder and what it **starts with**, then **Make and open**. It is a Lua game,
  so it needs no compiler. The starter kits (`kits/README.md`):
  - **Blank** (the default): an empty scene and one `scripts/main.lua`. No
    character, no level, no asset packs.
  - **3D base**: the animated character and the small world with stairs,
    walls to hang from and crates.
  - **2D base**: a tile level, a hero who walks and jumps, a 2D camera.
    Nothing 3D runs.

  **File > Import Starter Kit** adds the 3D or 2D base to a game later; your
  own files are never overwritten. A kit writes the game's `game.json`
  `"modules"` (no `"Player"`: no 3D character) and `"packs"` (an empty list:
  the game reads no shared asset packs, only its own folder).
  **File > Export as Starter Kit** saves the open game as a kit of your own:
  give it a name and a sentence about what it starts with, then **Export kit**.
  It copies the game's files (all but `game.json`, `README.md`, hidden folders
  such as `.khy/` and build outputs such as `logs/`) into your kits folder
  (`~/.local/share/KreativeKompas/kits/<name>/` on Linux; `KHY_USER_KITS`
  picks another), with the game's modules, packs, tags and mood. New project
  then shows it after the engine's kits, and Import Starter Kit offers it too.
  Exporting again under the same name replaces the old kit.
  A game can also give its own defaults for the player's settings in `game.json`
  `"settings"` (the shape of `settings.json`, e.g. `{"graphics": {"msaa": 2}}`).
  They replace the hardware target's defaults for that game; what the player
  saved and `KHY_MSAA` still win. The crowd demo uses it (MSAA 2 and "Keep the
  frame rate").
- **Open folder...** (top right): any game's folder on this computer (the
  folder with its `game.json`).

**Open** starts the game with the editor around it, in its own window, and its
Files view shows its folder. A game whose program is not built yet says
*Not built*: **Open** builds it first (a few minutes the first time, with a
progress bar) and then opens it, so no terminal is needed. **Build** compiles a
C++ game again after you changed its C++ code; Lua changes never need it. In an
install without the engine's source only Lua games run.

Inside a project, **File > Open Another Project...** opens the launcher in a new
window and keeps this one open.

A folder opens straight away, without the start screen, when it is named:
`./khy editor <folder or name>`, or right-click a folder in the file manager
> **Open with Khymera Engine** (the installer adds it, [INSTALL.md](INSTALL.md)).
Each project runs in its own window, so two editors can be open at once.

### The Projects page

`./khy editor` opens on the **Projects** page (task 227): every demo and
game, with a search box. Pick one to see what it is, what it is made of
(scripts, code, models, animations, textures, sounds) and its notes, which
open in the Code tab. **Double-click** it, or **Open in editor**, to start
that project with the editor around it; its Files view then shows its
folder. `./khy editor climb_race` opens one straight away. The page is a
tab in every project too (File: Projects, **Ctrl+Shift+O**).
`KHY_EDITOR_PAGE=projects` starts any program on it. A project opened this
way also has the live link on, so an AI agent can work in it beside you
([AGENT_TOOLS.md](AGENT_TOOLS.md)).

Opening a project from an editor that already has a game open asks first:
**Switch** closes this editor and opens the other in its place (**Save and
switch** or **Switch without saving** when you have unsaved changes), **Open
beside** keeps both open, **Cancel** opens nothing. The game this editor has
open is not started a second time. Each editor notes the game it has open in
`<game>/.khy/editor-open.json`; opening a game another editor has open says
so and asks (**Open anyway** or Cancel), because two editors on one game
overwrite each other's saves. A note left by an editor that crashed counts as
free.

**New game** (next to the search box) makes a new game from the starter
template: type a name (lower-case letters, digits and _, like `my_racer`)
and press **Make**. It copies `games/template` to `games/<name>`, names the
window after it and adds it to the build, the same as `./khy new my_racer`.
The new game is picked in the list; press **Open** (it is built first). Step `project.new=<name>` does the same for pictures.

Long lists (the Output log, a folder of thousands of files in the Files
view, the asset browser) draw only the rows in view (task 113), so the
editor stays smooth with them.

### Playing the game on its own

The green **Play** button (first in the strip above the scene view), Run >
**Play the Game** or **F5** run the game the way a player sees it: the
editor steps aside, the game unpauses and gets the whole window, the mouse
and the keys. A hint at the top says "Playing. F2: back to the editor" for
five seconds. **F2** brings the editor back where you left it; pause and
step stay beside Play for looking at one frame at a time.

While the editor is open the game's own menus are not drawn: a project opens
in edit mode, on your scene. The first **Play** shows the game's title menu,
as a player sees it; choose **Play** there (or press **Enter**).

### The icon

Every engine window carries the Khymera icon: the window icon comes from
`assets/branding/` (`khy::Window`, [BRANDING.md](BRANDING.md) to swap it),
and every program shares one
desktop identifier, `com.kreativekompas.khy` (`kAppIdentifier` in
engine/include/khy/Window.h; SDL gives it to Wayland as the app id and to
X11 as the window class). Windows and macOS show the window's own icon in
the taskbar and dock. Linux desktops (KDE, GNOME, Hyprland's bars) look the
icon up by that identifier in a desktop entry, so run once:

```bash
cd build/bin && ./khy install-icon   # no sudo; ./khy remove-icon takes it out
```

It writes `~/.local/share/applications/com.kreativekompas.khy.desktop`
(which starts the editor from that build) and the 512 px icon, so the
editor, the games and the demos all show the compass in the taskbar, and
the editor is in the desktop's app menu.

## The shell (phase 1)

The editor is laid out like VS Code, with a Godot-style scene tree, and
split into **views**, one per job (the map is in
[manual/editor.md](manual/editor.md) "Views"). Each part has a tooltip that
says what it is and its shortcut.

```
 menu bar: File Edit View Run Help | undo redo save | play pause step | command centre | layout toggles
 ┌──┬────────────┬──────────────────────────────────┬─────────────┐
 │V │ side bar   │ strip: the view's toolbar, files or tools      │
 │i │ (what the  ├──────────────────────────────────┤ Inspector   │
 │e │  view      │  the middle: the game, the code, │ (scene      │
 │w │  lists)    │  a graph, a generator, the UI    │  views, UI) │
 │s │            ├──────────────────────────────────┤             │
 │  │            │ panel: Problems  Output  the view's own tabs   │
 └──┴────────────┴──────────────────────────────────┴─────────────┘
 status bar: errors  warnings  strict  pause-on-error  running | selection or the open file | frame ms  fps  renderer  game
```

- **The view icons** (far left, top to bottom): **Scene** (the game in
  3D), **Code**, **Graph** (node graph, events, dependencies, World
  Blueprint), **Procedural** (Wave Function Collapse, voxels, kits),
  **Animation**, **Assets** and **UI**. Each view shows only its own side
  bar, middle and bottom tabs; Problems and Output are in every view.
  Clicking the view you are in again hides or shows the side bar. The
  view also follows what you open: double-clicking a script opens Code, a
  graph command opens Graph, an Animation command opens Animation,
  double-clicking a model in the scene opens Assets on it.
  `KHY_EDITOR_RUN=workspace.code` (also `.scene`, `.graph`, `.procedural`,
  `.animation`, `.assets`, `.ui`) opens one for pictures.
- **Side bar**: the small icons along its top pick what it lists, when
  the view has several:
  - **Scene tree** (Scene, Animation). The root is named after the game,
    with one node per kind: the camera, the look, lights, models,
    physics bodies, probes and portals, effects, particle pools and sounds
    (see [Effects, sounds, scripts and
    events](#effects-sounds-scripts-and-events-task-158)). Scripts and
    events are code, not parts of the scene, so they are not in the tree:
    find them in **Files** and the Code tab. Rows have
    coloured icons and guide lines (under each group's arrow, every dash
    ending the same gap before the child's arrow or icon; the top level
    has none). On the right of a row:
    - the **eye** shows or hides a model;
    - the **padlock** locks a model or a light: a click in the view goes
      through it to what is behind, it has no handles and the move keys
      leave it alone. The eye and its colour still work. Click the padlock
      again to unlock it. Locks are one undo step each and Save keeps them
      (`locked` in `editor_placed.json`);
    - the orange **script mark** shows that a script runs this model (it
      placed it and listens to events, or drives it with a state machine).
      Hover it to see which script and events; click it to see that script
      in the inspector, with its Open button.

    Right-click a row for its menu: Duplicate, Drop to Surface, Delete, Put in group.
  - **Project** (its own panel, under the scene tree; View > Show Project Files) shows the game's folder, as Godot's
    FileSystem dock; double-click a text file to edit it. Drag its tab anywhere, or out of the window. The scene tree
    lists only what is in the scene; scripts are files, so they live here and in the Code view. In the Code and UI
    views the side bar itself lists the folder. **New script** at its top asks for a name and makes
    `scripts/<name>.lua` (it runs when the game starts, like every script there) and opens it in the Code view.
  - **Search** searches scene nodes, files and commands at once.
  - **Systems** lists the game's modules. The eye toggle shows or
    hides a module's own panel, and a badge counts its problems.
  - **Assets**: the game's models and the installed packs, to drag in.
  - **Tools** (Graph, Procedural): the view's tools with a line each; one
    click fills the middle with it.
  - **Welcome** and **Settings** sit at the bottom of the icons; they open
    over the view as a tab, and closing it goes back.
- **Inspector** (right) shows every value of what you picked, in
  sections, and edits them (see [The inspector](#the-inspector-phase-2)).
- **Panel** (bottom) holds Problems and Output, tabbed with the view's own
  windows (Scene: Lighting, LOD, Ragdolls, Weapon Styles, Demo settings and the game's
  module panels; Animation: Animation, State Machine, Clip Viewer; Assets:
  Asset).
- **Status bar** (bottom edge):
  - errors and warnings: click to open Problems;
  - strict mode and pause on error: click to toggle them;
  - whether the game is running or paused;
  - the selection; in the Code view the open file instead: its errors
    and warnings, the cursor's line and column, the language, the
    language servers (clangd on/off, lua-ls on/off);
  - the frame time against the budget: green up to 80% of it, amber
    up to the budget, red over it;
  - fps, the renderer (Vulkan or OpenGL) and the game;
  - in a filmed or test run (or with `KHY_BUILD_STAMP=1`), the build's commit as the last item (red when the copy's
    `build-stamp.txt` names another commit). The game's own build line is then not drawn over the bar; it comes back
    as soon as the editor's bar is gone (F5 play in the whole window).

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
| F | Frame the selection: as close as keeps its whole box in 80% of the view | `scene.frame` |
| Numpad 7 | Top view: the free camera straight above everything shown, north at the top (a level's plan) | `scene.top` |
| Ctrl+G | Game input on or off | `scene.gameInput` |

Other ids include `view.files`, `view.systems`, `view.welcome`, `view.code`, `view.sceneTab`,
`view.graph`, `view.animation`, `view.machine`, `view.clips`, `view.lighting`, `view.tallPanel`, `graph.new`, `graph.save`, `graph.example.bat`, `graph.example.door`,
`view.modulePanels`, `layout.reset`, `run.toggle`,
`run.step`, `problems.clear`, `problems.strict`,
`problems.pauseOnError`, `output.clear`, `scene.snap`, `scene.grid` and
`scene.freeCamera`.

`KHY_EDITOR_RUN=view.settings,view.files` runs commands once, a few
frames after the editor opens. An unknown id logs a warning. An entry with
a frame number first waits for it: `KHY_EDITOR_RUN=ui.toggle,120:lod.flyAway`
starts the fly-away at the editor's 120th frame (after a show script has
framed its scene).
`KHY_EDITOR_SELECT=Sun` picks the first tree row whose name contains the
text, else the first whose name has all its words in any order (`door
shop`); `a|b|c` tries each choice in turn, so one picture job works with
the cloud's placeholder art and the real packs. `@character` picks a
model with bones that no character controller carries (an NPC, a
mannequin standing about) and `@player` the one a controller carries:
model rows end in their instance id (`#145`), which changes with the
packs installed, so pictures of a character use these. Finding nothing in 240
frames logs a warning with some names that do exist. `KHY_EDITOR_TOOL=rotate` starts with that tool, `KHY_EDITOR_FREECAM=1`
with the free camera, and `KHY_EDITOR_FRAME=1` frames the selection with
it. `KHY_EDITOR_VIEW=top` (or `top:<frame>`, 30 by default) opens on the top view
once the game has placed its level: pictures of a generated level's plan. `KHY_EDITOR_GRAPH` opens the Node Graph tab with a graph file, an
example's block id (`bat`, `door`) or `new`. `KHY_EDITOR_ANIM` and
`KHY_EDITOR_MACHINE` show a player or state machine by name,
`KHY_EDITOR_CLIP=Player:Walk_Loop` the clip viewer with a character and
clip (`KHY_EDITOR_CLIP_FRAME`, `KHY_EDITOR_CLIP_BONE`, `KHY_EDITOR_CLIP_TIP=1` for that bone's tip handle,
`KHY_EDITOR_CLIP_TAB=bones|notes|fixes|check|warp` with it),
`KHY_EDITOR_LOOK=golden_hour:fog` the Lighting panel with that mood and
tab (`sky`, `fog`, `colour`, `life`; or a view, `weather`, `lights`,
`bounce`; `1` for the panel alone; its mood wins over `KHY_MOOD`, which
only stands in for the game's own moods),
`KHY_EDITOR_WEATHER=storm` (or `rain:20`, over 20 seconds; `1` for the
view alone) its Weather view with that weather, started from the editor,
and `KHY_EDITOR_TALL=1` makes the bottom panel taller. Screenshots and tests use these.

### The Effects panel (task 158-37)

Bottom panel in the scene views, palette "Effects": a particle effect edited as data. Pick an effect (the built-in ones, the game's
own, ones you made), or **New** / **Copy** under the name beside it. Layers are on the left (add a stream of a kind, duplicate,
up, down, remove); the picked layer's settings are on the right in groups (What, Emit, Motion, Look, Over life, Forces, Trails,
Advanced), built from `khy/EffectFields.h`: numbers, ranges, colours (a colour picker), colour lists, curves (keys you add and
remove), the effect a particle spawns when it dies, and word choices. Every edit goes through the engine's own loader
(`ParticleLibrary::setEffect`): a wrong value is refused with the loader's reason and nothing changes; a good one changes the
effect everywhere it plays at once. **Play** shows it once, **Keep going** runs its streams while you tune, Undo/Redo go back,
**Save** writes `editor_effects.json` next to the game's scripts (whole-effect entries, kept beside the older per-layer ones).
`reset` beside a setting takes it out so the engine's own value applies again.
Curves (size and opacity over life) are drawn: the keys are spread evenly from birth (left) to death (right); drag a key up or down
(one drag is one Undo step), click the line to add a key, right-click a key to remove it (1 to 16 keys). The colour over life shows
as a strip above its colour swatches.
Picture script: `KHY_EDITOR_EFFECTS=explosion KHY_EDITOR_EFFECTS_STEP='set:spread=120,add:glow,set:life=[0.5,1.2],play,save'`
(with `KHY_EDITOR_TALL=1` for a roomier panel; separate steps with `;` when a value has commas, `KHY_EDITOR_EFFECTS_OPEN='Over life'`
opens only that group; `KHY_WINDOW=1920x1080` for a bigger picture).
Not done: removing an effect from the running game (the effect goes at the next run), moving a curve key sideways (keys are evenly
spaced by design), a live particle count.

### The Sound Graph tool (task 158-38)

See [SOUND_GRAPH.md](SOUND_GRAPH.md).

### Problems and Output

The log keeps the last 4000 messages and the last 500 problems
(`khy/Log.h`: `entriesSince`, `problems`, `problemCounts`). It counts a
problem as any warning or error.

- **Problems** lists each problem once, with a count. The same level,
  module and text count as one problem.
  - When the message names a place, like `level.lua:12:`, it shows in
    the Where column.
  - You can filter by text, show or hide errors and warnings, pick a
    module, copy the list or clear it.
  - The **Source** column says who found the problem: `log` (a module
    logged it), `lua-check` (the Lua checker), `json`, `yaml`, `markup`,
    `rcss` (the Code tab's own checks), or the language server's name
    (`clang`, `Lua`). They all use the same `khy::Diagnostic` shape, with
    codes such as L113 or J001. A Code row opens its file on that line.
  - **Check all scripts** (the checklist button, or the palette's
    "Check All Scripts") runs the Lua checker on every `.lua` in the
    game's folder and lists what it finds.
- **Strict mode** makes warnings count as errors. Zero warnings is the
  rule. The status bar turns red on any problem.
- **Pause on error** pauses the game when a new error comes in, or a new
  warning in strict mode, so you can look at it.
- **Colour numbers** (Editor Settings) sets how every colour field reads:
  0-1 (what Lua takes), 0-255 (paint programs) or a hex code. The small
  chip beside each colour field switches it too; the choice is kept. A
  colour with an alpha shows a checkerboard behind its swatch; one without
  (a light's colour) says so in the chip's tip.
- **Output** shows the log like a terminal: a dark framed well, Fira Code,
  each line with its time, a level tag (ERR red, WARN amber, INFO blue,
  DBUG and TRCE grey), its module and the text. Errors and warnings get a
  red or amber bar on the left. It has a channel per module, a lowest
  level, a filter, wrap and follow. The well is near black and solid and
  stays dark in light themes.
  - **Copy lines:** click a line to pick it, Shift+click another to pick
    the run between, Ctrl+A picks every shown line, Esc unpicks. Ctrl+C
    or right-click > **Copy line** / **Copy picked lines** puts them on
    the clipboard as `time LEVEL [module] text`; **Copy all shown** copies
    what the filters show.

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

### Icons, density and text size

Settings has an **Icons**, a **Density** and a **Text size** row; all change at once
and are kept in `prefs.json`.

- **Icons**: Monochrome (every icon white, the default) or Colourful
  (icons tinted by kind and status). It sits beside the colour themes:
  any theme with either icon set. `iconTheme` in `prefs.json` (`mono` or
  `colour`), `KHY_EDITOR_ICONS=colour|mono` for one run. A picture run
  (`KHY_SHOTS` set) is always Monochrome with the theme's own white, so
  every proof picture looks the same.
- **Your own icon colours**: `iconColours` in `prefs.json`. `mono` is
  Monochrome's one colour; a theme colour's name recolours, in
  Colourful, every icon drawn in it (`Orange` is the brand's icon
  colour; the names are `ui::Colour` in `khy/EditorUi.h`: Orange, Cyan,
  Magenta, Lime, Teal, Periwinkle, Good, Bad, Warn, Info...). Values are
  `#RRGGBB` or `#RRGGBBAA`; a wrong entry is skipped and named in the log.

  ```json
  "iconTheme": "colour",
  "iconColours": { "mono": "#E8E0FF", "Orange": "#FFB000", "Cyan": "#5BD7FF" }
  ```
- **Density**: Normal (room to breathe) or Compact (smaller paddings,
  spacing, indent and gaps between the panels). `density` in
  `prefs.json`, `KHY_EDITOR_DENSITY=normal|compact` for one run.
- **Text size**: 80% to 200%, every text, button and gap together.
  Ctrl+= bigger, Ctrl+- smaller, Ctrl+0 back to 100% (also View > Zoom
  In / Zoom Out / Reset Zoom in the command palette). `textZoom` in
  `prefs.json`, `KHY_EDITOR_ZOOM=1.5` for one run.

The side bar, the middle, the inspector and the bottom panel are islands:
a gap of the darkest background lies between them (VS Code's modern UI).

How every panel is laid out, and the helpers that do it (sections, label
and value rows, two-column split, tiles, wrapped messages, empty states):
[editor-ui-guidelines.md](editor-ui-guidelines.md).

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

### Themes

Settings has a **Theme** row. It changes the look at once and the editor
remembers it (`theme` in `prefs.json`).

| Theme | Id | What it is |
|---|---|---|
| Khymera | `khymera` | The engine's own look, as on its website: black and greys, white text, orange highlights. The default. |
| Khymera Light | `khymera-light` | White and light greys, black text, purple highlights. |
| Kreative Kompas | `kk` | The studio's look: night and plum, violet, orange icons. |
| Kreative Kompas Light | `kk-light` | The same violets on lavender-white panels. |
| Standard Light | `light` | Neutral light greys and one blue, as most programs ship. |
| Standard Dark | `dark` | Neutral dark greys and the same blue. |
| Classic | `classic` | One grey, white fields, square corners, a line with a light edge around every button: a 1990s desktop. No light or dark variant. (`retro`, its old id, still works.) |

Settings saved before Khymera became the default say `kk` because it was
the default then; such a file opens in Khymera once. A theme picked since
is kept as picked.

`KHY_EDITOR_THEME=<id>` picks a theme for one run without changing the
setting (for pictures of each).

A theme is one row of `kLooks` in `engine/src/EditorUi.cpp`: the colour
tokens, a few shades and its shape. The tokens keep their meaning in
every theme (in a light theme "Night" is light and "Mist" is dark), so
panels that ask for `ui::colour(...)` follow the theme with no code of
their own. All text is one colour, so every fill has to read under it:
`tests/test_editor_ui.cpp` measures the contrast of each theme (7:1 for
text on panels, 4.5:1 on buttons, fields, selected rows and tabs, 3:1 for
status and kind colours). The themes change the editor and the
developer UI only; a game's own menus keep the look the game gives them.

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
     Machine panels, then the clip viewer (the clips a project uses,
     bones drawn, notes on frames, bone fixes and joint limits) (done,
     below);
   - lighting, weather and sky: the Lighting panel (the moods, the sky
     dome with the sun, the clock's day, the sky, fog and colour look),
     then its Weather, Lights and Bounce light views (done, below);
   - cloth and hair, then crowds.
4. **Console and code editor** (done, see "Code tab" below).
5. **Launcher**: the Projects page with New game (done, above); the examples page is the cookbook in the manual.

### Code tab

The Code view. Open a file from Files (double-click). Lua, C++, JSON,
YAML, RML, RCSS and Markdown open as tabs across the top of the middle
(a dot on a tab: not saved; Ctrl+S saves the tab in front). The text is
always editable and always in colour, with line numbers in a gutter, on a
darker ground than the panels (in a dark look). A Markdown file shows its
preview beside it ("Show preview" at the end of the tabs).

- **Problems as you type.** A moment after you stop typing, the file is
  checked: Lua by the Lua checker (syntax, unknown engine functions with
  "did you mean", loops that never end, typos), JSON by its parser, YAML
  for tabs in the indent, RML/XML/HTML for tags that don't close, RCSS
  for braces, C++ for brackets, strings and comments that don't close
  (and a game file that includes SDL, Jolt, ImGui and the like instead of
  the `khy/` API), SQL (`.sql`) by SQLite's own parser. Nothing has to be
  installed for any of these. Each problem is underlined (red error, amber warning, a
  faint line for a hint), marked with a dot in the gutter and listed in
  Problems at the bottom (click a row to go there). The status bar counts
  the open file's errors and warnings.
- **Hover** a word for its docs: an engine Lua function shows its
  signature and tip from `engine/api/khy_lua_api.json`; an engine C++
  name shows its declaration, comment and `#include` from the public
  headers. Hovering a problem shows its message and tip.
- **Completion.** While you type a name, a list under the cursor offers
  keywords, the engine's Lua functions, the engine's C++ names (11,000+,
  from `tools/editor/gen_cpp_api.py`, run it after a public header
  changes) and the words in the file. Click one, or Ctrl+Space for the
  first; Esc hides the list.
  A name's hover text is the comment above its declaration (or after it
  on the same line); an enum value with none shows its enum's comment.
  `gen_cpp_api.py --ratchet` (CI) fails when a change adds a public name
  with no comment: the count in `tools/editor/cpp_api_undocumented.txt`
  may only go down (`--ratchet --update` after adding comments).
- **Ask the AI about code** (task 236, as continue.dev does it). **Ctrl+I**
  on a line or a selection opens a bar above the code: say what should
  change and press Enter. The assistant answers with a **suggested edit**:
  a diff above the code (red lines go, green lines come) with **Accept**
  (the lines change, unsaved, so Ctrl+Z and Ctrl+S work as usual),
  **Reject** and **Show the lines**. Nothing changes before you accept.
  **Ctrl+J** (or Ctrl+L) puts the selected lines in the chat's box, with
  the file and line numbers, to ask about them. Both are also in the
  **Edit** menu ("Ask the AI to Change These Lines", "Ask the AI About
  These Lines"). Outside the Code view's text, Ctrl+J still shows or
  hides the bottom panel.
  When the assistant shows you code it opens the file at the line and
  marks the lines with a band and its note: it pulses for the first
  seconds so your eye finds it, then stays until you click it (a mark
  that faded by itself was gone before you had read the answer);
  when it shows you a button, the button pulses for 1 to 3 seconds and
  you can click it as usual. Agents use the same through the live link:
  `goto`, `highlight`, `pulse`, `suggest` (docs/AGENT_TOOLS.md "AI tools").
- **Language servers.** If `clangd` or `lua-language-server` is on PATH
  (or named by `KHY_CLANGD` / `KHY_LUA_LS`), it starts the first time a
  file of its language opens. Its errors join the underlines and
  Problems, its completion comes first in the list, and clangd answers
  hovers on the game's own code. clangd finds `compile_commands.json` in
  a folder above the file or its `build/`. lua-language-server is given
  the engine's API as its library (`engine/api/lua/*.lua`, made by
  `tools/api_index/lua_index.py`), so `physics`, `hook`, `Vec` and the
  rest are known, with their docs, instead of "undefined global".
  `KHY_LSP=0` turns them off. The status bar says which ones run.
- **Waiting for a language server (pictures).** The step `code.waitServer`
  holds the timed `KHY_EDITOR_RUN` steps after it until the open file's
  server has loaded (lua-language-server's "Workspace loading" is over and
  its first problems are in; clangd's background index is not waited for),
  at most two minutes; `shot=<file>` then takes a picture and `app.quit`
  closes the program, so a picture never comes before the server is ready.
  A hover asked while the server was still loading is asked again once it
  is. Picture 12 of `tools/editor/code_shots.sh` uses them.
- **Live pages (task 222).** Saving an `.rml` page (Ctrl+S, or the step
  `code.save`) runs the scripts that show it (`ui.load`) again, so the game
  shows the new page at once; the Output says "reloaded (its page ... was
  saved)" and the status bar "the game shows it now". Saving an `.rcss` style
  sheet reloads the style sheets of every page. A `.lua` script reloads by
  itself within half a second. Picture: `ONLY=14 tools/editor/code_shots.sh`.
- **Quick fixes.** A problem the checker knows how to repair (a typo like
  `physics.boxx`: "Change to physics.box") puts a **lightbulb** in the
  gutter instead of the dot. Click it, or press **Ctrl+.** on that line,
  and the fix is made as one edit. Its hover says what it will do.
- **Lua console** (Ctrl+\`, View > Show Lua Console): type a line and press
  Enter; it runs in the game now and what it prints shows above it. The
  step `console=<lua>` does the same (`\c` for a comma).

For tests and pictures, `KHY_EDITOR_RUN` takes Code steps with an
argument (`,` separates steps, `frame:` delays one as usual):
`code.open=<file>`, `code.goto=<line>:<col>`, `code.type=<text>` (`\n`
newline, `\t` tab, `\c` comma), `code.hover=<line>:<col>`
(holds the tooltip there), `code.complete` (Ctrl+Space), `code.fix=` (the
lightbulb on the cursor's line, else the first in the file) and `code.save`.

```sh
KHY_EDITOR=1 KHY_EDITOR_CODE=games/climb_race/scripts/level.lua \
KHY_EDITOR_RUN="code.goto=3:1,code.type=physics.bo,60:view.problems" \
KHY_SHOTS=120:code-complete.png ./khy game climb_race
```

Known limits:

- A new text face applies at the next start.
- The game reads mouse positions in window pixels: a game that aims with
  the mouse under the editor should take away the game area's corner
  (`Application::gameArea()`). Clicks only reach it with Game input on.
- The OpenGL tier still draws the game over the whole window.
- Picking uses each thing's box, not its triangles: in a cluttered spot,
  click again from another side or pick in the scene tree.
- The grid is drawn over the picture (no depth), so it shows through hills.

## Scenes: which one is open, tabs, open and save

A scene is a file in the game's `scenes/` folder (`scenes/<name>.scene.json`). It holds what you place in the editor.
What scripts place, and your changes to it, are kept in `scripts/editor_placed.json` and show in every scene.

- **Which scene is open:** the Scene view's tab says it, for example "Scene view [town1]". A * means the scene has
  unsaved changes, and Ctrl+S saves them. "[no scene file]" means the game builds its world from scripts alone.
  File > Save Scene As makes the first scene.
- **Scenes as tabs:** each scene you open gets a tab over the toolbar. Click a tab to open that scene. If the open scene
  has changes, you're asked first: Save, Don't Save or Cancel. Don't Save takes the changes back first (also those
  to what scripts placed, which every scene shares) and writes nothing. Use + to open another scene in a new tab or make a new
  one. A tab's x closes it, and closing the open scene's tab opens its neighbour. Tabs are remembered per game, in
  `.khy/scene_tabs.json`.
- **Opening a scene:** in the Project panel, double-click a scene file, or right-click it and pick Open (current tab)
  or Open in New Tab. File > Open Scene lists every scene. File > Open Recent Scene lists the last eight. The Scene
  tree's Levels and scenes button lists both scenes and blockout levels.
- **Levels:** a blockout level (`levels/<name>.level.json`) opens in the Level panel. Double-click it or use Open in
  Level Panel. The game's scripts build the world from it.
- **The game's levels:** a game lists the levels its scripts build in game.json `"levels"` (docs/SCENES.md). They show
  by name at the top of File > Open Scene and of the Scene tree's Levels and scenes button. Each one is a submenu:
  **Open** its file (a level in the Level panel, a town layout in the Town layout panel), **Play from here** (the game
  starts over in that level: the editor sets the level's `option`, such as KHY_OPTION_LEVEL=site, and clears the other
  levels' options), and **Built by** with the scripts that build it, each a click from the code editor. Play keeps
  starting in that level until you pick another or use **Play from the start**.

The world holds one scene at a time, so another tab is a scene one click away, not a second world running beside it.

**The game's own world** is what the game's scripts build, plus what you place while no scene is open. Those placed
things stay in `scripts/editor_placed.json`. When you open a scene or use Save Scene As, they're set aside: the new
scene gets copies, and the originals stay saved. File > Open Scene > The Game's Own World brings them back.

Only File > Start the Game Here changes where the game starts (game.json `startScene`). Opening, making or saving a
scene in the editor never does. The game itself starts in `startScene`, or in its own world when that is empty. The
scene the editor had open last is only reopened by the editor.

## The scene view (phase 2)

The game draws in the middle only, at that size, so the panels never
cover it (Settings: "Game in its own view" turns this off). The game's
own UI stays inside the view too.

The middle is a panel like the others, **Scene view**, with its own tab,
the panel menu arrow and rounded corners; the scene toolbar sits at its
top. Any other panel (Docs, the Assistant, the Code tab's files) can be
dragged onto its tab bar to sit beside it as a tab, and the Scene view can
be dragged to another place, as in Unity and Unreal. Clicks on the game's
picture go to the scene (picking, the handles, flying), as before.

When the view is narrow the toolbar squeezes: the hint goes, then most
words, then the view toggles fold into one **View options** menu. If it
still does not fit, a scroll bar shows under its buttons and the
wheel over the toolbar scrolls it left or right, so every button can be
reached.

| Toolbar | What it does |
|---|---|
| Outlines (the box button) | Shows or hides the orange box round the picked thing, the faint box under the mouse and the picked copy's collider lines: off, a body posed on a bike has no bike box across it. A picked physics box shows its thick cyan box either way. Kept in the editor's settings. |
| Show colliders + invisible walls (the boxes button) | Every physics box within 150 m of the camera drawn as lines: solid ones in cyan, invisible walls and floors in magenta. With it on, invisible walls can be clicked in the view. An invisible collider's row says what it is: "Floor (invisible wall 1)", "Wall north (invisible wall 4)" (north is -z, by the side of the level's middle it stands on), "Ceiling" or "Block". A static box a script made (a road's box, an invisible wall) takes the Scale tool's handles, and its Centre and Half size can be typed in the Inspector; both are kept by Save (editor_placed.json "sizedBodies" and "movedBodies"). Kept in the editor's settings. |

**The view cube** (Kees 2026-12-09, Blender's and Unity's corner gizmo) sits in the scene view's top-right
corner: the world's axes as balls, X red, Y green, Z blue (the lettered ones are +, the hollow ones -). Click a ball
to look from that side through what the view looks at: +X right, -X left, +Y top, -Y below, +Z front (models face
+Z), -Z back. A side view is **Flat**: a long lens (6 degrees) from far back, so it reads nearly orthographic, with
the same size at the target, so pan, zoom and frame work as before. The button under the cube switches Flat and
Perspective; turning the view with the right mouse button goes back to Perspective.
The cube keeps clear of the game's own HUD (G704): when the game draws text, a bar, a picture or a coloured box
where the cube and its two buttons would go, it moves to the next clear corner (top left, then bottom right, then
bottom left). With HUD in every corner it is left out until the mouse comes near the top-right corner.
**Views** (the second button under the cube, Kees 2026-12-09 "the multi-view from the top, the side") opens three
flat panes down the scene view's left edge: the top, the front (+Z) and the side (+X) of what the main view looks
at, from twice as far back. Clicking a pane turns the main view to look from there. The panes are extra views
(`Application::views()`, `setCameraOverrideWithViews`), so the scene is drawn four times while they are open;
picking and the handles stay in the main view. Not while a game's split screen has the views.

In the Scene tree every row has an eye and a lock (Godot's and Unity's
hierarchy toggles): models, lights, physics bodies, meshes, effects,
sounds and the rest. A row they can't apply to shows them greyed, with
the reason in the tooltip. A hidden row's name is greyed; a hidden light
stays listed so it can be switched on again. Hiding or locking a body
or mesh is for the editor only (one undo step each): the game is not
changed. The save button carries an amber badge with the number of
changes not yet saved.

While the editor is open the mouse over the scene view is the editor's
(**Edit**). **Game input** (Ctrl+G, the keyboard button on the toolbar)
hands the mouse and keys over the view to the game, to play it; the
tools wait. Panels floating over the view keep their own clicks.

| Do | How |
|---|---|
| Pick | Click it. Lights show as bulb icons: click the bulb. Click empty space to clear. What a click would pick is outlined faintly under the mouse; the selection is outlined in orange. |
| Pick by shape | A click (left or right) on a model picks it only where its triangles are, in the pose it stands in now (a character's arm, not its bind pose): a click on the grass right behind a character, inside its box but past its body, picks the grass. A model with no triangles (an empty) is picked by its box. Physics bodies and breakables are picked by their boxes as before. |
| Pick what is behind | Several things under the mouse (furniture in a house, a tile on its road box): press **Tab** with the mouse over the view for the next one, nearest first; the status line says "Tab: 2 of 4 under the mouse: ...". Clicking the same spot again does the same. |
| Isolate | **H** with the mouse over the view (or right-click > **Isolate**): only the picked things are drawn and can be clicked (a road box keeps its tiles), so a chair in a house or a sign on a wall is easy to see and move. A line at the top of the view says it is on. **H** again (or right-click > **Show everything**) draws it all. Only the editor's picture: the game's physics, Play and Save see everything; Play turns it off. |
| Find overlapping things | Right-click > **Find overlapping things** (or the command `scene.overlaps`): the settle check. Props and breakables placed more than 3 cm into each other (they burst apart on Play) are found; the first pair's moving one is picked and the status line names both, the log lists every pair. A breakable's own pieces and things that never move are left out. **Ease overlapping things apart** (right-click, or the command `scene.easeApart`) is the gentle settle: each prop or breakable placed into another moves just out of it, the shallow way (a crate sunk 10 cm in the floor comes up 10 cm, two crates in each other each move half), a breakable as a whole; walls, the ground, locked things and things the editor can't move hold still. One Ctrl+Z puts them all back; Save keeps where they went. **F** on a thing walls or a roof would hide turns Cut away on. A breakable's Inspector says how it collides (each piece its own shape) and "paused (it would move: awake)" while the game is paused. |
| Select tool | **Q**: picks only, no handles. |
| Move | **W**: drag an arrow along its axis, or a square across its plane. |
| Snap to corners | The toolbar's corner button: a model moved with the arrows clicks its nearest box corner onto a corner of a model beside it (within a tenth of its size, at most half a metre), so road tiles, pavement and wall pieces meet edge to edge. A yellow square shows the corner it landed on; move it further away and it lets go. |
| Rotate | **E**: drag a ring. Every model turns about all three axes: lean a sign on a wall or tip a plank onto a step. Its turn is saved as yaw, pitch and roll (the Inspector's Rotation under Placement), in `editor_placed.json` and in the scene file (`"pitch"`, `"roll"`, left out when it stands upright). The sun shows rings in front of the camera with a line the way its light goes: turning them changes the mood's sun From and Height. Or drag the knob at the line's sun end (G932): the light then comes from where you put it, through the middle; one undo step per drag. A picked spot (G837) shows its cone with two knobs, with any tool: drag the one at the end of its axis to aim it, the one on its rim to make the cone wider or narrower; one undo step per drag. |
| Scale | **R**: drag an axis, or the middle for all three. |
| Local or world axes | **T**, or the globe button. Scale is always local. |
| Snap | The magnet button; the arrow next to it sets the steps (0.5 m, 15 degrees, 0.1 by default). Holding **Ctrl** while dragging does the opposite of the button. |
| Grid | The grid button: lines on the ground (y = 0) every metre, every 10 m from 50 m up, every 100 m from 500 m. The x axis is red, z blue. |
| Work light | The light-bulb button (palette: Toggle Work Light): a lamp at the camera that goes where it goes, to see the pieces of a dark level (a dungeon by torchlight) while editing. Only while the editor is open; the game's lights stay as they are. `KHY_EDITOR_WORKLIGHT=1` starts with it on. |
| Fly | Hold the **right mouse button** over the view: the mouse looks, **W A S D** move, **Q** down, **E** up, **Shift** four times faster, the wheel changes the speed (shown bottom left). This turns on the free camera. |
| Free camera | The camera button: the view draws from the editor's own camera. The game's camera stays where the game put it (the Camera row in the tree edits the game's). The wheel moves in and out towards what the middle of the view looks at (a surface, else the ground), each step a share of the real distance, so zooming back in from far away is as quick as going out. The middle button drags the view. |
| Camera settings | The camera-with-a-cog button beside the camera button (or **View > Camera Settings**): how the scene view moves, kept for you in every game (prefs.json), the same on any computer. **View distance** (1000 m as standard, 50 m to 40 km; quick picks 500, 1000, 2000, 5000 m) is how far the free camera draws; what it looks at is always drawn, and the game's own camera keeps the game's range. **Flying speed** (6 m/s; Slow 2, Fast 20, Very fast 80) is what W A S D fly at; the wheel while flying changes it too. **Turning speed** is the mouse's turn (1x). **Wheel zoom step** is the share of the way to what the view looks at one notch goes (15%; small is precise, large is quick). **Movement**: **Snappy** starts and stops at once, **Smooth** eases up to speed, glides to a stop and spreads a wheel notch over a moment (**Glide**, 0.25 s). **Back to the standard** puts all five back. Step for pictures: `camera.view=<metres>`. |
| Frame | **F**, or the target button: the free camera flies to the selection so it fills the view. F works wherever the mouse is, unless a text box has the keyboard; with nothing picked the status bar says so. |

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

## Building a level (task 158-4)

Put models in the world, copy them, move them about and look at the
level from above and the sides.

| Do | How |
|---|---|
| Find a model | The **Assets** view (the box icon in the activity bar, Ctrl+Shift+A): every model of the game's `models/` folder and the installed packs, with a filter. |
| Place it | Drag a row into the scene view: a ring shows where it lands (on the surface under the mouse, else the ground) and a green ghost box shows how big it is there, its size in metres beside the ring; let go to place it. Or pick a row and press **Place <name>** (the button names the picked model, so you see which one it puts down; or double-click): it lands where the middle of the view looks. The model's bottom sits on the spot; the grid snap applies. |
| Rename | **F2** with the Scene tree focused, or right-click > **Rename** (a double-click on a model's row opens it in the Assets view, it never renames): the name is typed in place (Enter keeps it, Esc leaves it). The tree shows it instead of the file's name; Save keeps it (`"names"` in `editor_placed.json`). Scripts: `models.name(inst)`. F2 anywhere else still hides the editor. |
| Groups | Right-click a model > **Put in group** (a new name, slashes nest: `Park/Oaks`), or drag a model onto a group's row (onto **Models** takes it out). Right-click a group: **Rename Group** (what is in it moves along; in the Inspector, double-clicking the group's name edits it), **Icon** (any of the 6261 Tabler icons: search them by name, page through them with the arrows under the 6 x 4 grid, and pick the icon's colour with the swatch right of the search bar; *Kind's own* takes them off), **Copy Group ID** (16 hex digits made once, kept when renamed), **Group Script** (makes `scripts/group_<name>.lua` the first time and opens it: it runs for everything in the group through `models.inGroup`), **Save Group as Prefab**. Kept by Save (`"groupInfo"` in `editor_placed.json`). |
| Nest (E10) | Any placed model can hang under any other, as deep as you like, as nodes do in Godot. Drag a model's row onto another model's row: it is shown under it and follows it from then on (move, turn or scale the parent with the handles or the Inspector and the whole branch comes along; undo takes it back). Right-click a model > **Add Child** makes a new cube, light, camera, empty... on top of it and under it, so an **Empty** is a real parent: hang a lamp, a sign and a crate on it and move them as one. Right-click > **Unparent**, or drag the row onto **Models** or a group, takes it off (it stays where it is). A model with children has an arrow: click the arrow to fold it, the rest of the row picks it. The Inspector shows **Child of**. A loop (a parent under its own child) is refused. Kept by Save (`"parents"` in `editor_placed.json`: each child's key and its parent's). Only models a script or the editor placed can nest (the game's C++ places the others again each run). Scripts: `models.setParent`, `models.parent`, `models.children`, `models.child` (docs/SCRIPTING.md). |
| Scene cameras (E9) | A camera made with **+ Add > Camera** (or any model) can be the one the game looks from: pick it and tick **The game looks from here** under **Scene camera** in the Inspector (Godot's Camera3D *Current*, Unity's main camera). Place and turn it with the handles like any node; **Pitch** tips it up or down and **Field of view** sets how wide it sees (0: as the game's own camera). **Look through it** puts the scene view's free camera where it looks; **Move it to the view** puts it where the scene view looks from now (one undo step). The game's own camera (the **Camera** row: its code sets it each frame, so its values there are live only) has **Make a scene camera here**: a camera placed exactly where the game looks from now, as wide, and used from then on, so a fixed camera like Zoë's Café's can be moved and edited. A cutscene (`camera.path`, `camera.hold`) still wins while it plays. Kept by Save (`"cameras"` and `"view_camera"` in `editor_placed.json`). Scripts: `camera.use(inst or name or nil)`, `camera.using()`. |
| Icons | Every kind shows the same icon in the Scene tree, the Inspector and search; a model made with + Add shows what it is (a camera, a light, a cube...). Right-click a model > **Icon**, or right-click (or click) the icon at the top of the Inspector, for an icon and colour of its own: the same picker as a group's. A picked colour shows also with monochrome icons. Kept by Save (`"icons"` in `editor_placed.json`). The ID and its copy button sit at the far right of the Inspector's top line. |
| Hide, lock | The **eye** on a model's row hides it, the **padlock** keeps it from being clicked in the view or moved. Both one undo step, kept by Save. |
| Duplicate | **Ctrl+D** (Edit > Duplicate, or right-click in the tree): a copy one width to the side, in the same group. The copy is picked; Ctrl+Z removes it and picks the original again. With several things picked all of them are copied, moved over by the width of the whole lot, as one step. |
| Copy, cut, paste | **Ctrl+C**, **Ctrl+X**, **Ctrl+V** (Edit menu, or right-click in the tree or the scene view). Copy puts every picked model on the system clipboard as text (`"khy_models": 1`: its asset, place, turn, size, tint, group and name), so it pastes into another scene, another project or a running editor. Paste makes new copies with new IDs; in the same game it lands one width to the side and keeps its group. Cut is copy then delete. Each is one undo step, and undo picks what was picked before. |
| Delete | **Del**: a model the editor placed goes; a model a script spawns (models.spawn) goes too: its script still makes it each run, but it stays away (not drawn, no collider, out of the tree; Save keeps it deleted, as Move into Scene keeps its originals). A static body goes with its look: the script models lying flat on its top when they cover at least half of it (a road's Synty tiles on its grey road box), and deleting one such tile deletes the whole road. A C++ model is hidden for now. Every other row deletes too (19 Dec): a script's lamp (light.point) stays off for good (Save keeps it); the sun, a mood's or the game's C++ light, a moving body, a module's mesh, an effect, a sound, a particle pool, a portal and the probes go for this run (the game's code makes them again next run). A picked group (click its folder row) deletes everything in it, models and lamps, as one undo step (right-click > **Delete Group** too). The land itself only opens the Terrain panel (see "The Terrain row"). Ctrl+Z brings it back and picks it. Paused, the change shows at once (the script bodies and the breakables are drawn again after an edit). |
| Groups move, hide and lock as one (19 Dec) | A group holds models and lamps: right-click a script's lamp > **Put in group** (or `light.point{..., group = "Car/Headlamp"}`). The group's eye and padlock act on everything in it (one undo step), its picked folder moves everything with the move handles or the arrow keys (lamps that are not locked come along), and Del deletes it all. A module's mesh hidden with its eye is really not drawn (its shadow neither). Live link: `command group.put=Car/Headlamp` files the picked model or lamp, `command group=Car/Headlamp` picks the group, then `command scene.hide`, `scene.show`, `scene.lock`, `scene.unlock` or `edit.delete`. |
| Move a body | Dragging a static body's handles (or `editor.move(nil, {x, y, z} [, turn])` with it picked, as for a breakable or a light) brings its look along: each tile keeps its place on it, saved as that model's own placement. |
| Lock, kept | The padlock on a static body or a breakable is kept by Save too (editor_placed.json "locked", `body:<place>` and `break:<script>@<cm>:<pieces>`); a moving body, a module's mesh or an effect is locked for this run only. The live link's `scene.hide`, `scene.show`, `scene.lock` and `scene.unlock` steps work on the picked row. |
| Land on the surface | **End** (Edit > Drop to Surface): the picked model drops onto what is under it. The toolbar's down-arrow button **Land on surfaces** (on by default) decides whether placed models land on what is under the mouse or on the ground plane. |
| Plans | The toolbar's labelled button **Plans / colliders** (the blueprint layout, Ctrl+Shift+4; also right-click a house or model, in the view or the Scene tree > **See inside on the plans**, G923): the scene view takes the top left quarter, beside three flat plans: **Top** (x and z), **Front** (x and y) and **Side** (z and y). Each shows the grid, the axes, every model's box, every physics box (brown fixed, violet moved by code, green free), the lights, the camera and the pick (orange, with guide lines to the edges and its name). Front and Side are slices: only what lies within 12 m of the pick (or the camera's target) along the view, so a town does not pile into one smear; **Shift+wheel** makes the slice deeper or thinner. Wheel zooms, right or middle drag pans, click picks the smallest box under the mouse, dragging the picked one moves it in that plan's two axes (snapped, one undo step), F frames the pick. |

Placed models are kept by Save in `editor_placed.json` under `added`
(`"editor#3": "POLYGON_Dungeon/SM_Prop_Barrel_01"`) with their place in
`models`; the game loads them after its scripts' `Init`. Scripts do the
same with `editor.add(asset, pos[, yaw])`, `editor.duplicate(inst)`,
`editor.delete(inst)` and `editor.drop(inst)`.

Save always writes into the **open project's folder**: its `scripts/editor_placed.json`,
its `prefabs/`, its `.khy/` (ids and history). A compiled game such as the Showcase runs its
scripts from the build's `runtime/scripts` copy, but what the editor saves for it goes to
`games/showcase/`, and the next run reads it from there (`ScriptModule::projectFolder()`,
`editsDir()`). Project Health's **Fix ids** is one undo step: Ctrl+Z puts every id file
back as it was.

## Adding things (+ Add)

The **+** button at the top of the scene tree (or right-click a row, or the tree's empty space, > **Add**) puts
something new in the scene, where the middle of the scene view looks. Drag an entry from the menu into the scene
view to put it where you let go.

| Menu item | What it makes |
|---|---|
| Cube, Sphere, Capsule, Plane, Cylinder, Triangle | a built-in shape with a collider (things stand on it and bump into it) |
| Light | a point light 2 m up; its diamond marker shows in the editor only |
| Camera | a place to look from, 1.6 m up; a script reads `prefab.point(copy, "view")` |
| Empty | an invisible point (a marker in the editor only) |
| Group | a new group in the scene tree, holding the picked model (or a new Empty) |
| Model... | opens the Assets view: drag a model from there |
| Viewport | three more views beside the scene view (top, front, side): Scene > Blueprint |

Every added thing is a **prefab of its own** in the project, so you can see and change what it is:

- `prefabs/cube.prefab.json` (then `cube2`, `cube3` ...): its `id` (also in its `.meta`), `role`, `model`,
  `shape` (kind and size, and `madeBy`: the C++ that makes the mesh), `collider`, `layers` and the other
  components, in plain JSON.
- `assets/shapes/cube.obj`: the mesh, written by the engine (`engine/src/ShapeMesh.cpp`, `khy::shapes::make`) from
  that size. Change **Size** in the Inspector and it is made again.

In the Inspector, **Open source** opens the prefab's file in the Code view, and **Shape code (C++)** opens the
engine's generator there, read only. Every shape stands on its origin (its bottom is at y = 0).

**Kind of shape** in the Inspector turns one shape into another (a cube into a triangle, a sphere into a capsule):
the mesh is made again, and with **Fit to the model** on the collider follows it. A triangle's collider is
**Mesh**: it fits the triangle's own corners, so a ball rolls down its slopes. The cyan lines in the scene view show the collider.

The same works in the file: after **Open source**, change `"kind": "cube"` to `"kind": "triangle"` (or `sphere`,
`capsule`, `plane`, `cylinder`) or a number in `"size"`, and press Ctrl+S. Within half a second the engine makes the
mesh again; a new kind with `"autoFit": true` also gets its fitted collider, written into the file, and the Code view
reads the file again by itself (it only asks first when you have unsaved edits there).

### What Play shows

A shape's colour is in the `.mtl` file beside its mesh (`assets/shapes/cube.mtl`, `Kd` red green blue, 0 to 1): an
orange cube, a blue sphere, a green capsule, a yellow cylinder, a red triangle, a grey-blue plane. Edit it there.

A game that never sets its camera (a new Blank project) looks through a **+ Add > Camera** when there is one, or else
frames everything in the scene, so **Play** shows what you made. To see a big scene whole it may draw further than the
game's own range (`camera.range`); that range comes back as soon as the game moves the camera itself. A game with no light at all (mood "none", no lamps)
that has shapes gets a stand-in sun with shadows; it goes away as soon as the game has a light or a mood of its own. A
game on mood "none" (the Blank kit) gets a plain white sun and an even light, so a shape's sides are shaded in Play too;
it is not listed in the scene tree, and setting a mood replaces it (docs/MOODS.md).

### Dropping files on the editor

Drag files from the file manager onto the editor window: each is copied into the game's folder (by kind, as the table
under "Import" below says; any file at all comes in), gets its id (`.meta` beside it), and the status bar says where it went. A file whose name is already
taken waits in the **Import** window, where you rename it or tick **Replace**. The Project panel opens to the new file
and picks it. A model let go over the scene view is placed there too, on the ground (or the surface) under the pointer,
as one dragged from the Project panel.

### Right-click menus

Everything has one, and every entry has its icon: the scene tree's rows and its empty space, the Project panel's files
(Duplicate makes "name copy.ext" beside it), folders (the folder's name on top, New Folder, Rename, Duplicate, New
Script, Import Files, Show as Tiles, Open in File Manager, Copy Path, Delete) and its empty space (the same for the
game's folder, without Rename, Duplicate and Delete: nothing is picked there), the Code view's text and line numbers (Cut, Copy, Paste, Select All) and its file tabs
(Save, Close, Close Others, Show in Project Panel, Copy Path), and the Output lines. A greyed entry's tooltip says why
it is greyed (Frame in View on the camera you look through, a sun or a mood: they have no place to fly to).

A thing's menu says what it is on its first line, in the scene view and on its Scene tree row alike, and both have
Hide / Show, Lock / Unlock, Isolate and the two See inside entries. A right-click on empty ground in the scene view (or on
the land with nothing on it) opens the ground's menu: **Add here** (a cube, light, camera... made on that spot),
**Paste here** (the copied models with the first one on that spot), **Find overlapping things**, **Ease overlapping
things apart**, and **Show everything**
while Isolate is on. The sky picks nothing: a mesh round the camera (a sky dome) is not what a click there means. Every
popup and menu has the theme's room inside it whatever panel opens it (the scene view pushes none for its picture).

**Deleting a file** (G100): right-click it in the Project panel (the Files list beside the Code view too) and pick
**Delete...**, or pick it and press **Del**. A folder goes the same way from its menu, with everything in it. It asks first, then moves the file to the game's bin,
`.khy/trash/<time>/<its path>`, so nothing is lost: **Ctrl+Z** puts it back (Ctrl+Y deletes it again). The list shows
the change at once, as it shows a file the editor made (+ Add component > Script) or another program made.

## Components (+ Add component)

The Inspector's **Components** section says what a thing does in the game. They belong to its prefab, so every
copy has them; each change is saved to the prefab's file at once and is one undo step. **Add component** on a plain
model makes it a prefab first.

- **Kind**: Prop, Weapon, Tool, Interactable or Pickup (`"role"`). Only a Weapon or a Tool gets the grip and
  forward hints; a name that sounds like a weapon is not enough any more.
- **Rigid body**: **Type** Static (never moves), Dynamic (falls and is pushed; **Mass** in kg) or Kinematic (moved
  by code, pushes what it meets), **Friction**, **Bounce**. A rigid body brings a collider with it.
- **Collider**: **Shape** Box, Sphere, Capsule or Mesh (a moving body uses the tightest lump around the mesh's corners), **Fit to
  the model** (on: it follows the model's box), or **Middle** and **Half size** / **Radius** / **Half height** by
  hand. A collider without a rigid body is a static solid. The picked copy's collider is a cyan wireframe in the
  scene view. **Make collider from mesh** fits a few boxes and rounded pieces to a closed model (**Parts**
  says how many at most) and makes the shape **Fitted** (docs/SHAPE_FIT.md; Lua: `shapes.fit`). A flat-sided model
  (a triangle, a wedge, a ramp) gets its exact outline as one part, and no part ever reaches below the model.
- **Collision layers**: a checkbox table, **Is on** and **Collides with**, one column per layer. Two things touch
  only when each is on a layer the other collides with. The names are on the game's own page (pick nothing, or the
  game's name at the top of the tree): **Collision layers**, kept in `game.json` as `"collisionLayers"`. In Lua:
  `physics.box{ layers = "Player", collidesWith = {"Default", "Player"} }`, `physics.layer(name)`, `physics.layers()`.
  A copy follows its prefab's picker while the game runs; `physics.setLayer(body, ...)` gives one copy its own. The Level
  panel has the same picker for a brush (not a cut): `blockout.boxes` hands its `layers` and `collidesWith` to `physics.box`.
- **Layers** (the game's own page): the names, and **Which layers touch**, a tick box per pair of layers. Unticked pairs
  pass through each other (Debris and Player, say) and are kept in `game.json` as `"layerPairsOff"`. A collider or script
  body that names no **Collides with** of its own follows this table (`physics.setLayer(body, layers)` too). Layers are not
  only for physics: every copy in the scene carries its prefab's layers (`ModelModule::layers`, khy/Layers.h), so another
  system tests one bit: the camera's see-through cuts only the layers in `Lighting::CameraCutout::layers` (all by
  default; put walls on a "Walls" layer and set it to that layer so floors and props stay drawn). Which layers it cuts is
  the game's own choice (G140): its script passes them (Chaos Buddies: `player.seeThrough(on, 0.8, WALLS)` in
  `arena.lua`), and the switch itself is that script's `tune.flag`, ticked on the script's own Inspector page (pick the
  script in the scene tree: its **Settings** list every `tune.flag` and `tune.number` it declares). The engine has no
  see-through switch of its own. `game.json` `"seeThroughLayers"` is still read (`physics.seeThroughLayers()`).
- **Trigger area**: a box that notices who walks or falls in (yellow wireframe). `prefab.inside(copy)` lists them. With **Only the player** on it ignores crates and enemies and notices only the game's character or a copy with Player control (`"onlyPlayer": true`).
- **Script**: `scripts/<prefab>.lua`, made and opened for you: `prefab.behaviour(name, { start = fn(copy),
  update = fn(copy, dt), entered = fn(copy, who) })`. `prefab.body(copy)` is the copy's own body: `physics.impulse` and
  `physics.setVelocity` work on it whatever made it (a cube from + Add too); `physics.remove` does not, remove the copy.
  `python3 tools/editor/prefab_body_check.py <bin folder>` checks this headless. A **Kinematic** body a script moves
  (a lift: `physics.setVelocity(prefab.body(copy), Vec(0, 1, 0))`) takes the model with it, and the editor puts it back
  when you stop (`tools/editor/kinematic_lift_check.py`). The file runs on its copies only while the prefab has
  the Script component: take the part off and they stop, put it back and they start again
  (`python3 tools/editor/script_component_check.py <bin folder>` checks it headless).
- **Breakable**: **Hits**; `prefab.hit(copy)` counts one, and at 0 the copy goes.
- **Sound**: a sound that plays from it, over and over, loudest close by. **File** picks a `.wav`, `.ogg`, `.mp3` or
  `.flac` from the game's `assets/` (Assets > Import, or a file dropped on the window, puts one there; a new Sound
  takes the first one), the play button listens to it once, **Volume** 0 to 4. While the game runs it shows under
  **Sounds** in the scene tree. A game with a sound library can name one of its events instead (`"asset": "fire.torch"`).
- **Player control** (no code): while the game runs, WASD or the arrow keys (the left stick) walk it and Space (pad A)
  jumps when it stands on something. **Speed** and **Jump** in metres a second. Adding it gives the prefab a dynamic
  Rigid body and a Collider (it stays upright); without a body it slides where it stands. F2 puts it back.
  **Win at score**: at that score "You win!" shows (0: no win).
  **Animate** (on): a model with a skeleton (a person) plays idle, walk, jog and sprint by itself, blended by how fast
  it moves, and a jump pose while it is in the air: no code. A model that came without walking clips borrows the free
  Universal Animation Library mannequin's (`assets/animations/UAL1_Standard.fbx`, Quaternius, CC0), matched by bone name.
  A model without a skeleton (a cube) is left alone. Off (`"animate": false` in the prefab's `"player"`): the model
  stays as it is, for a script that plays its own animations.
- **Kind = Pickup** (no code): while the game runs, a copy with Player control (or the game's character) that touches it
  collects it: it goes away and the score at the top of the game goes up by its **Points**. F2 puts every pickup back
  and the score starts again. Saved as `"pickup": {"points": n}` in its prefab.
- **Follow camera** (no code): while the game runs the camera follows it from **Distance** behind and **Height**
  above, eased. Put both on one thing for a game you can play without writing a line.
- **Chase** (no code): while the game runs it walks towards its **Target** (the player, or the nearest copy of another prefab) at
  its **Speed** and stops **Stop distance** short of it. **Stay on the ground** on: it falls under gravity and only moves
  sideways; off: it also rises and sinks towards the target. Saved as `"chase": {"target", "speed", "stopDistance",
  "stayOnGround"}` in its prefab. Add component gives it a dynamic Rigid body and a Collider, as Player control does.
- **Spin** (no code): while the game runs it turns round its own up axis at **Speed** degrees a second (360 is one
  turn a second; a negative speed turns the other way). F2 puts it back as you placed it. Saved as
  `"spin": {"speed": 90}` in its prefab. A falling rigid body turns by its own physics instead.
- **Move between two points** (no code, a lift or a moving platform): while the game runs it goes from **Point A** to
  **Point B** at **Speed** metres a second, stays **Wait** seconds at each end, and comes back, over and over. A and B
  are metres from where you put it (0 0 0 and 0 3 0: a lift 3 metres up), so every copy moves from its own place. Add
  component gives it a kinematic Rigid body and a Collider, so whoever stands on it rides along. F2 puts it back as you
  placed it. Saved as `"mover": {"a": [0, 0, 0], "b": [0, 3, 0], "speed": 2, "wait": 1}` in its prefab.

- **Vehicle**: the model becomes something to ride, a motorbike (two parts named "wheel") or a car (four). Add
  component writes `scripts/<prefab>.lua`: walk up and press E to get on and off, W A S D drive, Space brakes by hand.
  Its **Engine power**, **Weight**, **Steering**, **Get on within** and, for a bike, **Lean** show in the Inspector as
  game settings (click the game's name at the top of the Scene list), and changing one makes the vehicle again with
  it. A bike starts at 150 Nm and 240 kg, a car at 450 Nm and 1300 kg. Where the rider sits and holds on are the
  **Interactions** shapes `seat`, `hand_l`, `hand_r`, `foot_l` and `foot_r` of the placed model: move them, then
  **Save interactions**.

Ctrl+Z takes back an added component (and Ctrl+Y puts it on again), like any other edit.

**Play and the editor.** While the editor is open, everything the editor placed holds still where you put it (a
dynamic body is held, so you can place it in the air). **Play** (F5) lets go: a dynamic cube falls onto the plane.
**F2** brings the editor back and puts everything where it was, so you can try again. Copies a script made move
whenever the game runs. A game whose `game.json` lists modules without `RigidBodies` has no physics: the
Components section says so and **Turn on physics** adds it (restart the game).

### Bodies a script made

A box or ball a script made (`physics.box`, `physics.sphere`) shows under **Physics bodies** in the Scene tree. Its
Inspector says **Made by** (the script and line) with **View source**, which opens the Code view at that line.
**Friction**, **Bounce**, **Material** and **Layer** change while the game runs (live only: the script makes the body
again from its line when it reloads). **Shape** and **Density** come from that line. **Save as prefab** (also on the
row's right-click menu as **Save as Prefab**) saves it as a prefab file with its shape, size, collider, rigid body,
friction, bounce and layers, so its copies are edited in the Inspector without code.

## Prefabs (task 158-5)

A prefab is a model with the things that belong to it: the light in a
lantern, where a torch's fire starts, the hand socket on a sword's grip,
its crackle sound, a candle that stands on a table. One file per prefab,
`<game>/prefabs/<name>.prefab.json`; every copy follows the file.

| Part kind | What it becomes | Fields |
|---|---|---|
| Light | a point light (`light.point`), or a spot with a Cone above 0 (G837; it shines down the part's -y, Turn aims it) | colour, intensity, range, shadows, cone |
| Effect | a particle effect by name (`fx.names()`), started with the copy | name, size |
| Sound | a looping 3D sound event (`audio.play` names) | event, volume |
| Model | another model that moves with this one | asset, scale |
| Socket | a named place and turn to hold or attach things | - |
| Origin | a named point where something starts (fire, a muzzle flash, a spell) | - |
| Prefab | another prefab, with all its own parts: a scene in a scene | prefab (its name), scale |

Every part has a name, a place and a turn in the model's own space. The Inspector's rows for the picked part come from
its description (`parts::prefabPartKind()`, docs/PARTS.md): `prefabPartUsesField` says which rows each kind has.

| Do | How |
|---|---|
| Place one | **Assets** view, **Prefabs** at the top: drag a row into the scene, or pick it and press Place. Ctrl+D copies a copy. |
| See its parts | Click the copy: its parts show as rings with their names (sockets and origins with a line for their forward), and the inspector gets a **Prefab** section: which file, how many copies, the parts. |
| Move a part | Click a part in the list: the gizmo moves and turns that part, not the model. One undo step per drag. Its fields (place, turn, colour, range, asset, volume, name) are under the list. |
| Add or remove | The **Light**, **Origin**, **Socket**, **Effect**, **Sound** and **Model** buttons add a part at the middle of the model (lights and origins at the top); the bin removes one. |
| Save | **Save prefab** (or Ctrl+S, which saves every changed prefab): writes the file. Every copy in the level follows the change at once, before and after saving. |
| Make one | Pick a plain placed model and press **Make prefab**: a new prefab named after the model's file, with the lights inside its box (plus half a metre) as light parts. The model becomes its first copy. |
| Make one of a group | Right-click a group in the Scene tree > **Save Group as Prefab**: its first model is the base, the other models its Model parts, a prefab copy in it a Prefab part, the lights among them its lights. The group stays; place copies from Assets > Prefabs. |
| Put one inside another | The **Prefab** button adds another prefab as a part (pick which in its field). Change the inner prefab and every copy, everywhere, follows: a guard prefab carries the torch prefab, a market stall carries crate stacks. |

Scripts: `prefab.spawn("wall_torch", {pos = p, yaw = 90})` places a copy
(a model like `models.spawn`'s: move it with `models.move`, the parts
follow), `prefab.point(inst, "fire")` gives where a part is in the world
now and its forward, `prefab.parts(name)`, `prefab.list()`,
`prefab.of(inst)`. From Lua the editor takes `editor.add("prefab:wall_torch",
pos)`, `editor.part("glow")` (pick a part of the selected copy) and
`editor.makePrefab(inst)`; `editor.select(inst)` picks any model as a click does. A dev build reads a changed file again within
half a second, so a prefab edited by hand updates in the running game.

Prefabs inside prefabs are Godot's scenes in scenes and Unity's nested
prefabs. A prefab may not hold itself: past eight levels deep the engine
stops and says so in the log.

A copy costs what its parts cost: a file is plain data, at spawn each
part becomes the one light, emitter, sound, model or prefab it names. Not in yet:
changes to one copy only (overrides) and a prefab's own tab to edit it
apart from the level; the inspector edits the file for every copy.

The dungeon demo's `prefabs/wall_torch.prefab.json` is the example: a
torch with its glow, flame, crackle, the `fire` origin and the `grip`
socket. `KHY_OPTION_PREFAB=1` (scripts/prefab_show.lua) puts a copy in front of
the camera and picks its glow light, for a quick look or a picture.

## Physics: make a model solid (colliders)

Click any model (a Synty road tile, a wall, a crate): near the top of the
Inspector is **Physics**. Its header says *not solid* or *solid, N parts*.
For a floor, road tile or pavement, **Components > Kind > Static ground
(walkable)** does the same in one pick: a box fitted to it on every copy.

| Part | What it does |
|---|---|
| Make it solid | One click: **Box** (its own box: a tile or a wall is walked on exactly where it shows), **Convex (automatic)** (the model's points wrapped in one shape with no dents: rocks, crates, props) or **Exact shape** (its own triangles, dents and holes too: floors, road tiles, ramps, stairs, a wall with a door hole). It replaces the parts there were. Convex or Exact again on one part of that form changes nothing (no empty undo step). |
| Add a part | **+ Box**, **+ Sphere**, **+ Capsule**: more parts for an L, a table's top and legs, a post. |
| One piece of a house | Pick a breakable, then double-click one of its pieces (a wall panel, a post), or right-click it > **Select this piece**: the outline goes round that piece, the move handle moves only it, Del deletes only it, right-click > **Hide this piece** hides only it. The Inspector's **Pieces** section has Show/Hide, Delete, Put back, Whole house and Put every piece back. One undo step each, kept by Save (G943, docs/BREAKABLES.md). A click on the house picks all of it again. |
| Edit colliders | Right-click a model > **Edit colliders**, or, with colliders shown (the toolbar's boxes button), double-click the model in the scene view: the part under the mouse (or its first) is picked with its handles, and the Inspector opens at Physics. A model that is not solid yet says how to make it so. |
| A part's row | Click: its handles in the scene view (W moves, E turns, R sizes it). Double-click: the camera goes to it too. The picked row shows its **Shape** (change it any time), **Size** and **Middle** in metres, and **Remove this part**. Every change is one undo step. |
| Not solid | Takes every part off. |
| Save colliders | Writes `interactions.json` (Ctrl+S does too). |

A fault in `interactions.json` (a typo, an unknown `"collider"` such as `"blob"`) is an error in the Problems panel and
a red line in Physics; until it is fixed the editor keeps the shapes it read before and won't save over the file.

The parts are kept per asset in `interactions.json` (`"kind": "body"`, with
`"collider": "sphere" / "capsule" / "convex" / "exact"`; a box writes
nothing), so every copy has them, also the copies a script places. They
stay where each copy stands (kinematic): the player walks on them and bumps
into them. The selected model's parts are drawn as orange wireframes. To
make a copy fall and be pushed, give an editor-placed copy a rigid body:
Components > + Add component > Rigid body.

## See inside a house: cut away, hide, lock, plans

Houses and other breakables can be looked into without breaking or moving
anything:

- **Cut away** (the scene view toolbar's layers button, or right-click a
  house > **See inside (cut away)**): breakable pieces whose middle is over
  a height are not drawn, so you look into the rooms from above. Right-click
  sets the height 1.5 m above the house's floor; the field beside the button
  changes it (one storey is about 3 m). Clicks go through the cut to what is
  under it. Only the editor's picture: the game, its physics and Play keep
  every piece, and closing the editor turns it off. Models (Synty props) are
  not cut.
- **Hide** (the eye on its Scene tree row, or right-click > Hide): not drawn
  and not picked. Only the picture: its physics stays, so nothing wakes and
  nothing standing on it falls. Save keeps it hidden. Delete takes it out of
  the physics too.
- **Lock** (right-click > Lock): clicks go through it to what is behind or
  inside it.
- **See inside on the plans** (right-click, or Ctrl+Shift+4): the Blueprint
  layout's top, front and side plans show every outline, the furniture
  inside a house too.

## Interactions (task 158-6)

What a thing is to the game and where a body meets it, per asset in the
game's `interactions.json`: every copy of a model shares them (a prefab copy
uses `"prefab:<name>"`, else its model's). Click any model: the inspector
has an **Interactions** section.

| Part | What it does |
|---|---|
| Tags | Click the usual ones on and off (interactable, pickup, inventory, garbage, sittable, openable, breakable, climbable) or type any word. The game's rules read them: `interact.has(inst, "pickup")`. |
| Only this copy | (task 158-10) This copy keeps its own tags instead of its asset's: a crate that is garbage in the street but not in the shop. Filed as `"copy:<key>"` in `interactions.json`; a generated piece's key is its generator, seed and placement (`gen:wfc/7#12`), so the same seed tags the same piece again; a script's model uses its script key (`level.lua#3`). Off: it follows its asset again. Lua: `editor.tag(inst, tag, on, thisCopy)`. |
| Grab point | Where a hand holds it and how. Its centre is on the handle's axis (y along the handle), the palm comes from +z. **Hand**: power grip (a torch, a sword), pinch (a key, a cup's ear), two hands on the sides (a crate), by the leg (a chair), by the handle, hooked (a bucket, a lantern's ring). **Who**: either, right, left or both hands. The scene view shows a **ghost hand** closing round it as that shape does. |
| Sit area | Where a body sits: a box, or a plane when its height is 0 (a seat's top). The arrow is the way the sitter faces. |
| Use zone | Where a body stands to use it (a door's handle side, a lever's front), facing the arrow. |
| Collider | (158-24) A solid box the physics keeps where each copy stands (`"kind": "body"`): the player stops at it and things hit it. The runtime adds one kinematic box per copy and moves it with the copy, so no code is needed. A character's collider keeps to its torso (about 0.25 m each way), not its arms. |
| Move a shape | Click it in the list: the gizmo moves and turns it. Its place, turn and half size are under the list. One undo step per drag. |
| Add | **Grab point** (a third of the way up), **Sit area** (on top), **Use zone** (in front), **Collider** (its box, a character's torso), placed for the model's size. |
| Save | **Save interactions** or Ctrl+S writes `interactions.json`. A dev build reads the file again within half a second when it is edited by hand. |

A generator's rules read the tags: `gen.place(level, { ontag = { garbage =
function(inst, tag) ... end } })` runs once per placed piece per tag it has
(its own, else its asset's), and `gen.tagged(pieces, "bin")` lists the
pieces with a tag.

Any shape works on any object: a square torch can be held like a box.
Scripts read them with `interact.points(inst [, kind])` (where each shape is
now, its forward and up, half size and hand), `interact.has`,
`interact.tags`, `interact.inside(inst, "seat", pos)` and
`interact.near(pos, radius, tag)`. `player.hold(model)` without a `grip`
takes the model's first grab point (its height on the model and the
handle's radius). `editor.shape("grip")` picks a shape of the selected
model from Lua.

A grab point's **Finger room** (millimetres, 0 to 20) loosens the hand: the
closed fingers stop that far from the handle (`"room"` in metres in
`interactions.json`). Raise it a little when fingers go into a handle; the
ghost hand shows it at once, and a game picks it up the next time the thing
is taken in hand (Kreative Destruction's sledgehammer: grab points `top` and
`bottom`, the `top` one's room counts for both hands).

The dungeon demo's `interactions.json` gives the torches a power grip and
the chest a use zone; `KHY_OPTION_INTERACT=1` (scripts/interact_show.lua)
puts a torch in front of the camera with its grip picked, for a look or a
picture. Not in yet: the reach and grab animation using the hand shape
for the finger pose (the IK takes the grip height and radius today), and
tags per copy (158-10).

## The Assets view: which way a thing points, and where it is held

Double-click a model in the scene (or right-click it > **View asset**, or
pick it and click the Assets icon). The middle shows the scene framed on
it, with the model's **own axes** drawn from its middle as labelled
arrows: +X red, +Y green, +Z blue (the minus sides fainter). The
**Asset** tab at the bottom shows:

- its file, its size in its own axes and its **definition** (its entry
  in the game's `interactions.json`, which every copy shares);
- **Forward**: which of +X, -X, +Y, -Y, +Z, -Z it points along (a
  sword's blade tip, a gun's muzzle); **Up**: its top. The arrows say
  FORWARD and UP. Click the chosen one again to clear it (code then
  guesses, as `khy::fitGun` does). Kept as `"forward"` and `"up"` in
  the entry (`interact::Entry::forward`, `up`);
- **Where a hand holds it**: its grips. Pick one and the gizmo moves and
  turns it, with the ghost hand showing the hold; **Flip** turns the
  hand 180 degrees along the palm (a weapon held back to front), **Turn
  90**; **Add grip** puts a power grip along the forward axis near the
  back end. The first grip is what a wielded weapon uses (combat).
- **Save** writes `interactions.json`; tags, sit areas and use zones are
  in the Inspector's Interactions section.

Steps for pictures and tests: `asset.forward=+y`, `asset.up=+z`,
`asset.addGrip` (on the picked model), and `scene.click=<x>:<y>` clicks
the scene view at that share of its width and height (0..1).
`tools/editor/asset_shots.sh` takes a sword and a gun from the installed
packs (`tools/editor/asset_proof/scripts/weapons.lua`).

## Import, and the asset browser's pictures (task 66)

The Assets view's side bar says what it holds at its top (the game's prefabs, surfaces and models, from its own assets
folder and its packs; E3 of Kees's b68 review) and shows the models either way, by **Show as: List | Pictures**, the one
in use lit: **Pictures** (each model rendered once and kept in the cache folder, `khy/Thumbnails.h`) or **List** (names). The pictures come when the editor opens at start
(`KHY_EDITOR=1`, `./khy editor`, `./khy open`), which adds the
thumbnail module; a game run alone pays nothing for them. Click to pick,
double-click to place, drag one into the scene.

Each model's size and pivot (G926): a list row shows the full name and, at its right end, the size in metres
(x, y, z); the tip of a row or picture says the same and where the model's **pivot** sits ("bottom corner" for a Synty
road tile, "bottom middle" for most props): the point Move and Turn hold and typed X/Y/Z place. The box is kept beside
the picture in the cache (`<picture>.box`), so a picture made before this is drawn once more. While dragging a model in,
an orange dot marks where its pivot will land; a picked model shows its pivot as an orange dot too (Outlines on).

**Import** (next to Place) opens the system's file dialog; dropping files
on the window works too. The **Import** window lists each file with:

| Part | What it does |
|---|---|
| Name | The file's name in the game, without its extension (`models.load("game/<name>")`). |
| Replace | Write over a file of that name already there. Off: such a file stops the import and says so. |
| Skip | Leave this file out. |

A file whose first bytes are not what its extension says (a damaged picture, a text file named `.fbx`, an empty
sound) is refused before anything is copied: its row says so in yellow, and so does Problems. Cancelling the file
dialog imports nothing and opens no window.

**Import** copies them into the game's own folder. Every file comes in; nothing is refused for its kind (Kees
2026-11-26). Each row shows the kind's icon and a note: green when the engine reads it, grey when it is only kept.

| Kind | Extensions | Goes to | What the engine does with it |
|---|---|---|---|
| Model | fbx obj gltf glb (also dae 3ds ply blend usd stl) | `assets/models/`, with the files it needs | reads fbx, obj, gltf, glb; the others are kept, not read yet |
| Picture | png jpg tga bmp hdr ktx2 dds | `assets/textures/` | draws it |
| Picture made into a .png | webp gif psd pnm ppm pgm pic | `assets/textures/`, the original and `<name>.png` | draws the .png |
| Picture not read yet | tif tiff exr avif heic jxl svg | `assets/textures/` | kept |
| Sound | wav ogg opus mp3 flac (also aiff mod xm it) | `assets/sounds/` | plays wav, ogg (Vorbis or Opus), opus, mp3, flac |
| Video, AV1 WebM | webm with AV1 inside | `assets/videos/` | plays it (the video player: double-click it; khy/Video.h) |
| Video, any other | mp4 mov mkv avi ogv m4v wmv mpg, VP9 webm | `assets/videos/` | kept as it is: nothing is re-encoded on its own (Kees 2026-11-26). Select it: the Inspector shows its details and **Encode to AV1** (below). |

**Videos in the Inspector.** Selecting a video shows what it is: codec, size, frames a second, length, bit rate, pixel
format, sound and file type (the engine's own reader for AV1 WebM, FFmpeg for the rest), and whether the game plays it.
The game plays AV1 in WebM, decoded by the engine on the processor (dav1d), so it plays on every graphics card, old
ones without AV1 hardware too. For any other video it says why not (H.264, H.265 and AAC are under patent pools, so the
engine has no decoder for them) and offers **Encode to AV1**, which only runs when pressed: FFmpeg makes an AV1 WebM
copy with Opus sound beside the original (`<name>.webm`, or `<name>-av1.webm` when that name is taken), on a thread of its
own, with a progress bar in the Inspector and the percent in the status bar. The original stays as it is. FFmpeg (an
LGPL build, run as a separate program, never in a game) is found as `KHY_FFMPEG`, in the editor's `tools/ffmpeg/`
folder, or on PATH; without it the button is greyed and says so.
| Text and code | md txt rst | `docs/` | opens in the code editor |
| | lua | `scripts/` | runs it, as every script |
| | c cpp h hpp | `src/` | opens in the code editor |
| | rml rcss | `ui/` | the game UI reads it |
| | json yaml toml ini csv xml | `assets/data/` | opens in the code editor; scripts read it |
| | py gd cs js ts and any file whose bytes are text | `assets/text/` | opens in the code editor |
| Shader | glsl vert frag comp hlsl wgsl spv gdshader ... | `assets/shaders/` | kept, opens as text |
| Material | mtl mat material tres | `assets/materials/` | kept, opens as text |
| Font | ttf otf (also woff woff2) | `assets/fonts/` | reads ttf, otf |
| Zip | zip | `assets/<its name>/`, every file as it is | unpacked on a thread of its own, one file at a time, so a zip of any size works (ZIP64 too); the status bar counts the percent. A name that would land outside the folder stops it. |
| Anything else | exe, ... | `assets/other/` | kept: "unsupported (generic file)" |

A model the engine reads shows in the asset browser at once, picked. The game's
folder is the project's (`KHY_PROJECT_DIR`, set by the Projects page and
`./khy open`), else its scripts' folder. The rules are
`khy::assetimport` (khy/AssetImport.h, tests/test_asset_import.cpp).

Steps for pictures and tests: `import=<path>` imports at once (replacing),
`import.ask=<path>` puts a file in the Import window.
`tools/editor/import_shots.sh` imports three repository files into a
scratch project and takes both pictures.

## Export (task 66)

**File > Export Game** makes a folder and an archive of one game that a
player downloads and runs. Pick the **Game** (every built game and demo;
the one the editor was opened on comes first), the **Version** (in the
names), **Into** (the repository's `dist/export/` by default), **For** and
**Build it first**, then **Export**.

**Build for** is a list of targets with a tick each (rule 4: a row you can press): **This PC**
(ticked at first), **Linux binary**, **Windows .exe**, **Android APK**; **Linux AppImage**, **Windows MSI
installer**, **macOS app** and **iOS app** are greyed out with the reason. One **Export** builds every
ticked target, each into its own folder, and each row shows building, done or failed. **Show debug
console** sits under the Windows row; **Include assets** and **Build it first** are under **Options**.

| Target | You get | How it is built |
|---|---|---|
| This PC | `<Into>/this-pc/<game>/` (the folder to zip) and `<game>-this-pc.tar.gz` | the build the editor runs from |
| Linux binary | `<Into>/linux/<game>/` and `<game>-linux.tar.gz` | the Ubuntu container |
| Windows .exe | `<Into>/windows/<game>/` with `<game>.exe` and every DLL beside it, and `<game>-windows.zip` | on this PC, in the Windows build container (MinGW-w64) |
| Android APK | `<Into>/android/<game>-<version>-android-arm64.apk` that starts the game | on this PC, in the Android build container (NDK) |

A game or demo that is not built yet is listed too ("not built yet"): Export builds it first, with every build line shown in the window, so no terminal is needed.

The folder holds everything the game needs (program, libraries,
`runtime/`), so zipping it and sending it works anywhere. Tick **Include
assets** to bake in the Synty art, animations and sounds the
game really opens (and nothing else); see [EXPORT.md](EXPORT.md).

Windows and Android need Docker, once (docs/BAKING.md "Once: Docker");
the first export for each makes its container (10-30 minutes, a few GB
for Android), later ones build only this game into
`build-docker/<platform>/`. The game's own files (its project folder's
scripts, assets and UI, as the build copies them) go in; paid art never
does. Install the APK with `adb install -r <file>.apk` or copy it to the
phone and tap it. The window shows each step as
`tools/packaging/export_game.py` prints it (build, copy, the paid-art
check, packing) and ends with **Ready: <archive>**; **Show it** opens the
folder. It keeps running with the window closed. What goes in, and why
paid art is refused: docs/RELEASES.md "One game". Step for pictures:
`export.go`, and `KHY_EDITOR_EXPORT_SHOT=file.png` takes the picture of
the window once the export has finished, then quits
(`tools/editor/export_shots.sh`; `FOR=windows` or `FOR=android` in front
of it presets **For** through `KHY_EDITOR_EXPORT_FOR`). The game picked first is the one the
editor runs.

## Search everything (158-40i)

One search box finds anything in the editor and the game. Open it with the
big box at the top (it says "Search <game> and the editor"), **Ctrl+P**, or
**Shift twice** (outside a text field), and type part of a name; letters
in order are enough ("tml" finds Timeline). The hits come in groups, the
group with the best hit first:

| Group | What it finds | Picking one |
|---|---|---|
| Commands | every view, panel, tool and menu action | runs it |
| Settings and controls | every editor setting and every named section, field, button and tool of every panel (`EditorSearchIndex.inc`, about 500) | opens the panel, scrolls to it, opens its section and outlines it in orange for two seconds (`ui::reveal`) |
| Scene | what the game is made of right now: models, lights, bodies, sounds... | picks it; the inspector shows it |
| Files | every file of the game's folder, any depth | opens it the way its kind opens (Code view, Node Graph, model) |
| Lua API | every Lua function, table and hook | the Docs panel on it |
| Cookbook | every recipe | its script in the Code view |
| Manual | every manual page and every heading in it | the page in the web browser, at that heading |

Up/Down pick, Enter goes, Esc closes. `>` first searches commands only
(Ctrl+Shift+P). The **Search** side bar is the same search, with more hits
per group. A word that is only in a control's tooltip still finds it,
ranked last.

The controls' list is made from the panels' source:
`python3 tools/editor/gen_search_index.py` reads every `ui::section`,
`ui::explain`, `ui::fieldLabel`, `ui::prop`, `ui::tile`, `ui::button` and
`ui::toggle` name with its tooltip, and the panel's command
(`--check` fails CI when a panel changed and the list was not remade).
Ideas: IntelliJ's Search Everywhere (Shift twice, one box for actions,
settings, files and symbols;
<https://www.jetbrains.com/help/idea/searching-everywhere.html>) and VS
Code's settings search, which takes you to the setting
(<https://code.visualstudio.com/docs/getstarted/settings>). For pictures and
tests: `KHY_EDITOR_SEARCH=<words>` types into the box when it opens,
`KHY_EDITOR_SEARCH_PICK=<frames>` presses Enter that many frames later.

`KHY_PICK_FOLDER=<path>` (developer builds) answers every folder dialog with that path at once, for tests and pictures on
a machine with no folder dialog (the launcher's Open folder... in the cloud runner, proof check U2). The live link's `ping`
also says `mouseCaptured` (who has the mouse: proof check G123).

## Help: the manual in the editor

The **book** button in the activity bar (above Home) opens the **Manual** tab inside the editor: the pages on the left
(the manual first, then every other document, with **Find a page** and **Inside pages** to search their text), the
page on the right as plain text, and **Open in browser** for links and pictures. It starts on the manual's front page.

**Help > Manual** (Shift+F1, or "Manual" in the command palette) opens the
whole manual in your web browser from the program's own folder:
`runtime/manual/index.html`, every page of `docs/` as a book in parts and
chapters (Getting started, Your first game, How-to guides, ... Reference),
with a side bar, a search box, how-tos with marked screenshots and the Lua
and C++ reference. It needs no internet and no server: the build makes it
(`khy_manual`, `tools/docs_site/book.py`, standard library Python) and the
play folder carries it. A program without it (a
build without Python) opens `docs/manual/index.md` in the Code view's
Markdown preview instead, and failing that the docs site. **Help > Docs on
This** (F1) opens the Docs panel on the function under the cursor; the
**Docs** panel lists the Lua API and the cookbook. Exports leave the manual
out: it is for the people making the game, not for players.

## Hints: what a thing is missing (158-24)

Pick a model and the inspector (and the Asset tab) says what it is missing,
one line each, with one button that adds it. The fix goes into the asset's
entry in `interactions.json`, for every copy; Ctrl+Z takes it back and Save
keeps it.

| Hint | When | Button |
|---|---|---|
| This character has no collider | It has bones and nothing in the physics stands where it is (no collider shape, no character controller, no ragdoll or body inside its box) | **Add collider**: a `body` shape on its torso |
| This weapon (or pickup) has no grip | Its name says weapon (`Wep_`, sword, pistol, rifle, axe ...) or it is tagged weapon, pickup or inventory, and it has no grab point | **Add grip** |
| Which way does this weapon point? | A weapon whose forward is not set | **Set forward**: opens the Assets view with its axes |

No hint shows for a model whose file is in neither a pack nor the game's
folder: nothing could be kept for it. Which hints apply is
`khy::editor::modelHints` (khy/EditorHints.h), so a new hint is one `if`
there and one case in `EditorModule::runHint`. Step for pictures and
tests: `hint=collider` (or `grip`, `forward`) runs a hint's button on the
picked model.

## The Material Editor

**View > Panels > Materials** (in the Scene and Assets views), or right-click a model in the scene, a model file in
Project, or press **Edit materials** in the Asset panel. Like Unity's material Inspector and Godot's material editor:
every material, every value, a preview ball, and nothing written until Save.

- **The list** (left, with a search box): the picked copy's model at the top, then **Made of (library)** (what things
  are made of: steel, brick, wood ...), **Models in the game** (each loaded model with the materials inside it) and
  **Material graphs** (opens one in the Graph view). An unsaved one is marked `*`.
- **A model's material**: base colour, metallic, roughness, emission, the five maps (albedo, normal, roughness,
  metallic, emission: type a path, drop one from Assets > Textures, or pick from the list), alpha test and opaque.
  Live on every copy. Its **Physics** rows say what the model is made of (saved at once to `prop_materials.json`);
  **This copy only** gives the picked copy its own colour (`models.setMaterialColor`, live only). The reset arrow on
  each row goes back to the model file's value; **Revert** goes back to what is saved, **Use the file's** drops the
  whole change.
- **From a graph** (over a model's material): pick a material graph from the game's `materials/` folder (made in the
  Graph view: noise, bricks, cells, colour ramps..., or by `matgraph.bake` from a script) and a size (256 to 2048
  pixels), then **Bake onto it**: the graph is baked to its five maps in `materials/<graph>/` and they go on this
  material, with base colour, metallic and roughness set to 1 so the maps show as baked (emission only when the graph
  glows somewhere). One undo step; Save keeps it in `model_materials.json`. Change the graph and bake again for a new
  look (as Substance's bake onto a mesh's material, or Blender's Bake on a material's image nodes).
- **A library material**: its label and sign line, colour, metallic, roughness, its picture on broken pieces, and
  every physics number: density, crush, pull, shear and hit strength, per-cell strength, how it breaks, piece size,
  grain, dent, tear, bend and fold, stiffness, crush energy, hollow wall, crack strength and run, contact time,
  bullet resistance, the speed it stops, ricochet angle, hit sound and particles. **Duplicate** makes a new one
  (`steel_2`) to change without changing everything made of steel. **Stylise** is a placeholder until the engine's
  per-material stylise settings land.
- **Save** (or **Ctrl+S** while the panel has the keys) writes a model's changes to `model_materials.json` and the
  library's to `materials.json`, both in the game's folder; the engine reads both when the game starts. The model
  file itself is never changed: the change is laid over it by material name when it loads, as Godot's external
  materials and Unity's material remap keep the source file (`khy/ModelMaterialOverrides.h`). **Undo** and **Redo**
  (Ctrl+Z, Ctrl+Y) are the editor's, one step per drag.

**The Shaders tab** lists every shader: the engine's own (`engine/shaders`, when this install has the source) and
the game's `shaders/` folder. Pick one to see its stage, GLSL version, includes, and every parameter read from its
source (`khy/ShaderInfo.h`): push constants and uniform blocks with their fields, storage buffers, samplers and images
by set and binding, inputs and outputs by location, specialisation constants, each with its comment. The source shows
below, read only. **Open in Code** opens it in the Code view (an engine shader read only); shaders are compiled with
the build (Vulkan), so a change shows after a rebuild, never live.

## Textures on breakable walls

Pick a breakable wall in the viewport (or its body in the Scene tree): the Inspector's **Made of** section shows its
material. **Texture** takes a path, a file dropped from **Assets > Textures** or one from its list; **Texture size** is
how many metres one repeat covers and **Texture tint** paints it. Everything breakable made of that material shows it
at once, broken pieces too; it is saved to `material_looks.json` in the game's folder (docs/MATERIALS.md).

## Surfaces (task 158-7)

What a model is painted with, and which way its faces point. Click any
model: the inspector has a **Surfaces** section.

| Part | What it does |
|---|---|
| Materials | Each material of the model with its colour swatch, how many meshes and triangles use it, and its images: albedo, normal, roughness, metallic, glow. A texture the file names but this machine lacks shows in orange with the name the file gave. The tooltip has the numbers (metallic, roughness, cut-out, opaque). |
| Show faces | Marks the model's biggest triangles in the scene view: a green line along the way each faces (its front, the side that is drawn and lit) and a red one behind (its back). A wall showing red toward the room is built the wrong way round. |
| Texture | Paints the model with another image in place of its albedo textures (materials with no albedo keep their colour). Synty packs ship recoloured versions of one atlas (Texture_01_A, _B, _C). Pick one under **Beside its textures**, or drag one from **Assets > Textures** onto it. **Every copy** on: every copy of that asset takes it; off: only this copy (a model a script or the editor placed). A copy's own wins over its asset's. **Its own** puts the model's textures back. One undo step each. |
| Paint | Only for a model with paint slots (materials named Paint, Paint2, Paint3, Decal; G448): a colour picker for each colour slot it has (Main, Secondary, Tertiary) and a Decal row that takes a picture dragged from **Assets > Textures**. A drag is one undo step; the arrow puts a part's own back. **Every copy** as for Texture. A paint a script set shows too, and is kept once changed here. See docs/MATERIALS.md "Paint". |
| Save | Ctrl+S keeps them in `editor_placed.json` (`textures` per copy, `assetTextures` per asset; `paints`, `assetPaints` the same for Paint), as paths in the game's or the packs' folder; they are put back whenever such a model is placed, and at start for the game's C++ models. |

Scripts: `models.texture(inst, file)` paints a model the script spawned for
this run (`nil` puts its own back). From Lua the editor takes
`editor.texture(file [, everyCopy])`, `editor.paint(paint [, everyCopy])` and `editor.faces(on)` on the selected
model. The swap is the renderer's per-instance texture override, one
texture set per image, so many copies with the same texture still draw
together. Not in yet: a different texture per material of one model, and
picture thumbnails of the textures (the list shows file names).

The dungeon demo's `KHY_OPTION_SURFACE=1` (scripts/surface_show.lua) puts a
wall piece in front of the camera with Show faces on;
`KHY_OPTION_SURFACE_TEXTURE=<file>` also paints it.

## Generated by (task 158-8)

Why a generated piece is where it is. Click a model a generator placed: the
inspector has a **Generated by** section.

| Part | What it says |
|---|---|
| Generator | Which generator made the world, its version and seed. |
| Stage, Rule | The generator's stage that placed the piece and the rule in it ("wall: rock on the north side of an open cell", "a torch marker gets its kit piece"). |
| Cell made by | What decided the piece's grid cell before any piece went down: for a WFC level the tile, how far it was turned and its block. |
| Cell, Room | Its grid cell (from 1, as Lua counts) and the room it belongs to, with the room's kind. In the scene view the cell is outlined orange and the room teal on the floor. |
| Piece, World | Which placement of the layout it is, how many pieces of the same world stand in the scene now, and the layout's fingerprint. |
| Show its room / cell | Looks down on its room (or its cell and the cells around it) from above at an angle, so the outlines read (palette: Show Its Room). |
| Whole world | Looks down on the whole level it belongs to (palette: Show Its Whole World). |
| Copy command | Copies the `./khy gen ...` command that makes the same world: run it in the play folder for the map, or change one parameter and compare. |

Scripts put a layout down with `gen.place(layout [, {origin, group,
fallback}])`: each kit piece becomes one of the script's models (moved and
saved like any other) and keeps its story; `gen.origin(inst)` gives it back.
A layout's `placements` carry the same fields (`stage`, `rule`, `source`,
`cellX`, `cellY`, `node`); they are not part of the layout's bytes, so
fingerprints did not change. A game's C++ generator can tell its own pieces'
story with `ScriptModule::markGenerated`. The dungeon and WFC generators tell
theirs; the crowd demo's city is next (it was being edited in task 156j).

The dungeon demo's `KHY_OPTION_GENERATED=1` (scripts/generated_show.lua)
makes a WFC level beside the camera, picks one of its walls and shows the
whole level from above with the work light on.

## One building model (task 158-9)

A generated world is one document that both the 2D plans and the 3D view
edit. The dungeon and WFC generators write a **blueprint** next to their kit
pieces (`gen::Layout::blueprint`, `khy/Blueprint.h`): each wall is an edge
(a side of a grid cell: key `e:<storey>:<x>,<y>:<side>`, x and y from 0,
side `n`, `s`, `w` or `e`), each torch, chest or key an item
(`i:torch@3,4`), and the rooms are its nodes' cells. Every placement that
stands for a wall or an item carries its key.

| Where | How |
|---|---|
| Top plan (Blueprint layout, Ctrl+Shift+4) | The world's walls drawn over the outlines: white as made, yellow added by hand, orange a door, red dashed taken out, teal diamonds for items. Hold **Alt**: the wall place under the mouse lights up; **Alt+click** takes a wall out (or puts one back, or adds one where there was none), **Alt+Shift+click** makes a door. |
| Generated by (inspector) | **Blueprint** names the picked piece's key; **Take out**, **Make it a door** / **Make it a wall**, **As made**, and **Regenerate**, with how many hand edits the world has and the file that keeps them. |
| Palette | Take Out of the Blueprint, Make It a Door, Make It a Wall, Put Back as Made, Put the Whole World Back as Made, Regenerate the World. |
| Lua | `gen.edit(world, key, change)` (`"remove"`, `"restore"`, `"wall"`, `"door"`, `"window"`, `"open"`) and `gen.blueprint(world)`; `gen.origin(inst).blueprint` is a piece's key. |

A change shows in the 3D view at once (the piece goes, or the new one
stands), is one undo step, and is saved in the game's folder as
`blueprints/<generator>-<seed>.json`. The generator's own output never
changes: the same seed makes the same world and the same keys, and
`gen.place` lays the hand edits over it every time. So **Regenerate** (which
runs the placing script again) keeps a removed wall removed and a door a
door. Pieces taken out still count in a script's model keys, so moves made
in the editor to the pieces after them stay with the right piece.

The dungeon demo shows it: `KHY_OPTION_GENERATED=1 KHY_OPTION_BLUEPRINT=1`
(see its README). The crowd demo's city (`FloorPlan`) does not write a
blueprint yet; the World Blueprint view (task 174) reads this same document.

## Building floor plans (task 158-9b)

View > **Building Floor Plans** (palette: Building Floor Plans, Graph view) edits the inside walls of the buildings a module keeps for
the editor: the crowd town's houses and flats. Each building's plan is drawn from above in the town's own frame
(cell (0, 0)'s corner at the building's origin, turned by its yaw), so you see the walls where they stand. A white
line is a wall, orange a doorway, teal an opening, red dashed a wall taken out by hand. Move the mouse over a wall
and it lights green; **click** takes it out (click again to bring it back), **Shift+click** makes it a doorway.
Every change is saved for that building at once (`city-<seed>-b<unit>.json` in the crowd demo's folder of your user data, or the folder
`KHY_TOWN_EDITS` names; never in the source tree, BUG 218-32; edits that ship with the demo in `data/blueprints` are read, and the
ones in your folder win) and is one undo step. **Rebuild town** makes the town again with the edits laid over the
plans. Wheel zooms, middle or right drag pans, **Fit** frames every building, the **Storey** slider picks the floor.

A module offers its buildings by also being a `khy::BlueprintHost` (`khy/BlueprintHost.h`): the buildings with their
plan document, origin and yaw, where edits are kept, and how the world is made again. The engine knows no demo; the
editor finds the host among the application's modules. Test steps: `KHY_EDITOR_CITYPLANS_STEPS=fit,removefirst,rebuild`
(also `storey:N`, `remove:<id>:<key>`, `door:<id>:<key>`, `restore:<id>:<key>`), one every 10 frames.

## World Blueprint (task 174)

View > **World Blueprint** (palette: World Blueprint) shows one generated
world three ways side by side, all from the same layout and its blueprint
(see "One building model"):

The window opens big over the scene view the first time; after that it keeps
the size and place you gave it (this run, and the next through imgui.ini).

| Pane | What it shows |
|---|---|
| Graph | The rooms by depth from the entrance (left to right) and the links between them: orange needs a key, dim is a second way round, yellow dashed was opened by a hand edit. A yellow ring and "n hand edits" mark rooms you changed. |
| Grid | The cells from above: floors, rock, corridors, doorways, the walls (white as made, yellow added, orange doors, red dashed with a ring taken out), items (teal), the rule book's route (gold), start (green) and end (red). |
| 3D | Floors, walls and doors, items, the colliders (cyan; gates orange) and the navmesh built from them (green), turned with a right-drag and zoomed with the wheel. |

Click a room, a cell or a wall in any pane and the other two ring it.
**Alt+click** a wall in the grid or the 3D pane takes it out (or puts it
back), **Alt+Shift+click** makes a door: the same hand edits as the scene's
top plan, saved in `blueprints/<generator>-<seed>.json`, so a world that
stands in the scene loses the wall too, and the graph marks the room.

The bar: the generator (dungeon or WFC) and its seed (**New seed** takes
the next), the **Stage** slider (runs the generator only up to that stage,
as `./khy gen ... --stopAfter`; **Play stages** steps through them),
**Rebuild** (runs it again; a world standing in the scene is made again
too), **Playtest** (puts the world in the scene unless it is there, moves
the player to its spawn with `player.teleport`, runs `hook.Run("Playtest",
pos, yaw)` and plays), **Copy as command** and **Copy as Lua**, and the
Colliders and Navmesh switches. The generator and the navmesh run on a
worker thread, so the editor keeps its frame rate while a world is made.

It opens on the world the scene's picked piece belongs to, else the last
dungeon or WFC run a script made. The graph pane takes its rooms from the
generator; `khy::worldview::setGraphSource` lets the dependency graphs of
task 211 (`khy::dep`) supply their own. Palette commands for scripts and
proof runs: World Blueprint: Play the Stages, Pick the Wall, Take Out the
Picked Wall, Playtest.
## Dependencies (task 214)

View > **Dependencies** (palette: "Dependencies") shows a game's dependency graph
(`khy/DepGraph.h`, [DEPENDENCY_GRAPHS.md](DEPENDENCY_GRAPHS.md)): what the player must do,
get and reach before the end. Nobody drags boxes: the graph is the truth, the drawing is made
from it every time it changes (`khy/DepLayout.h`).

- **Graph:** layers left to right (what comes first is on the left), crossings swept out
  (barycentre sweeps, the best order kept; the status line says how many before and after),
  long links through waypoints, loops drawn with one link turned round in red.
  **Swimlanes** split the rows into bands: per room (or area), per player, or per act.
- **Matrix:** a row and a column per node in play order; a mark says the row needs the column.
  Every mark under the diagonal is a good order; a red mark above it is a loop.
- **Time:** each step starts when its needs are done, at the earliest, for its minutes;
  the critical path is bright. Steps without minutes get a striped quarter minute.

The **check** runs on every change: the bar is green when the game can be finished and red
when it can't. Each node is ringed red (an error is about it), amber (a warning) or green
(reached and fine). Each problem is in plain words, a soft lock included ("if you use the only
Small key on the Bone gate first, you can't open the Iron door any more"), with buttons that fix
it: add a spare key, make it come back, make the door keep it, move a key in front of its lock,
add a key, take a loop's need away, mark a side quest, let one player do a co-op step. Rest the
mouse on a problem to light its nodes. Ctrl+Z takes any change back.

Editing: click a node to pick it and change it on the right; drag from one node to another to
link them (the kind under **New links**); **Add** makes a node linked after the picked one;
Delete removes it. **Save** writes khy::dep's JSON (`./khy dep check` reads it) into the open
project only: the path box is a path in the project (`dependencies/<name>.json`). A sample from
the program's own `samples/` folder stays as it is; Save keeps your copy in the project's
`dependencies/` folder. A path outside the project is refused, and the line under the graph says why. **Generated
dungeon** makes a dungeon (rule book zelda, the seed beside it) and opens its rooms, locked
doors and keys (`dep::fromLayout`).

**Kids mode:** big nodes and text, few words, the graph view only, and a need that would make a
loop is refused with the reason ("No loops! ... Nobody could ever do either"), its loop ringed.

Palette: `view.dependencies`, `dependencies.openBroken`, `dependencies.openGood`,
`dependencies.openDungeon`, `dependencies.fixFirst`, `dependencies.graph` / `matrix` / `time`,
`dependencies.lanes`, `dependencies.kids`, `dependencies.tryLoop`, `dependencies.undo`.
`KHY_DEP_FILE=path` opens a file the first time the window opens.

## The events graph

View > **Events Graph** (or **Show in the events graph** on an event in the
inspector) shows the game's hook events as wires between three columns:

| Column | What it lists |
|---|---|
| Runs it | What ran events: **engine (C++)** for the engine's own (Think every frame, Hit, Spawn...), or a script that called `hook.Run`. The wire to each event is as thick as how often, with the count at its end. |
| Event | Every event that ran or has a listener, in name order. Its tooltip says what it means (the engine's list of events) and how often it ran. |
| Listens | Every `hook.Add`: the script, the hook's name and the line its function starts on. Double-click opens the file. |

Rest the mouse on any box: its wires light up and it says what it is.
Click picks its row in the scene tree (the inspector shows the rest). The
filter keeps the events, scripts and hooks whose name has that in it. It
reads `ScriptVM::listing()` twice a second; `hook.Run` counts who ran each
event (`Listing::firedBy`, "" for the engine).

## Levels of detail (task 125)

View > **Levels of Detail** (or **Show its level of detail** on a picked
model) shows how the automatic levels of detail ([LOD.md](LOD.md)) treat
the scene right now:

| Part | What it does |
|---|---|
| Switches | **Levels of detail** on/off, **Impostors** on/off, **Bias** (above 1 keeps detail further away, below 1 drops it sooner; default 2), **Busy above** (more copies than this shrink the bias in use; shown as "in use"), **Cross-fade** seconds, **Defaults**. Live only: the game's settings (`graphics.autoLod`, `lodBias`, `lodFade`, `impostors`) set them again when they change. |
| Now | Copies drawn simpler and triangles saved, counted every frame from the levels the view drew (copies the GPU culls included: their level is worked out as the shader picks it), copies cross-fading, copies drawn as cards last frame. |
| Copies at each level | A bar per level (full, L1, L2, L3, card) with how many shown copies sit there, counted every frame as the view drew them (GPU-culled copies too). |
| Picked model | Its level now and whether its file has an impostor card; a table of its triangles at each level (a part with nothing simpler stays full) and the distance each level, then the card, starts at for a copy at the model's own size, with this view and the bias in use. **Build its levels** makes them when no copy has been small enough yet (palette **Levels of Detail: Build the Picked Model's Levels**, step `lod.build`). **Bake its card** (no bones) bakes an impostor into the game's `impostors/` folder, as `khy_impostor` does, and uses it at once (about a second; palette, step `lod.bakeCard`; a card baked again shows after a restart). |
| History | The share of copies below full over the last 20 seconds, newest on the right: it climbs as the camera flies away. |
| Fly away | The scene camera flies back (and a little up) from where it is for five seconds, faster and faster: the bars and the history show detail dropping. Palette **Levels of Detail: Fly Away**. |
| Show levels in the scene | Writes each copy's level over it in the scene view, larger than the panel's text on a dark plate: L1 green, L2 lime, L3 amber, card violet; full detail unmarked. Nearest first, and a label that would cover another is left out, so a level seen from above stays readable (at most 1500). |

Palette **Levels of Detail: Drop Detail Sooner** sets the bias to 0.25 and
turns the labels on, to see what the simpler levels look like up close.
The panel only calls `ModelModule`'s public LOD functions (`modelLods`,
`buildLods`, `findImpostorAgain` for the picked model); it changes nothing
in how levels are built or chosen.

**Baked ahead.** `./khy bake <project>` builds every model's levels into
the model cache and the missing impostor cards into `<project>/impostors/`
(not committed: they are drawn from the art), so the game never simplifies
a mesh in the middle of a frame (`khy_impostor --lods --missing`, LOD.md).
Pictures: `tools/editor/lod_shots.sh`.


## The Path traced panel (task 68b)

View > **Path Traced** (Scene view, bottom tab) holds the path-traced reference view ([PATH_TRACE.md](PATH_TRACE.md)):
tick **Path-traced reference view** and the scene view shows the same scene path-traced, built up while the camera holds
still, with **Path traced n / 1024 samples** in its corner; untick it to compare with the real-time picture. The panel
shows the samples so far (or why this device can't trace), **Restart**, and **Bounces**, **Samples**, **Sun** and
**Sky** with **Defaults**. `pathTrace.toggle` flips it from the palette; `KHY_PATH_TRACE=1` starts any game with it on.
Pictures: `tools/editor/path_trace_shots.sh`.
## Tooltips everywhere (task 158-11)

Every control in the editor says what it does when the mouse rests on it.
`tools/editor/tip_audit.sh [BIN_DIR] [OUT_DIR] [PROGRAM...]` checks it: it
opens each program with the editor (`KHY_EDITOR_TIP_AUDIT=file`), the editor
shows every view in turn (scene tree, files, search, systems, problems,
output, console, animation, state machine, clips, lighting, voxels, WFC,
assets, welcome, settings, code, node graph, UI, the palette) while ImGui's
item hooks list each control drawn, and writes the ones that had no tooltip.
After the views it brings every other docked panel to the front in turn (a
module's Performance window, a demo's settings), since a panel behind a tab
draws nothing. It runs once with nothing picked and once per pick (`KHY_TIP_PICKS`, default
a model, a light and a sound) so the inspector's sections are seen too, and
fails on any gap. CI runs it on the dungeon demo and the editor.

For code: `ui::tip`, `ui::explain` and every `ui::` widget count. After a
plain ImGui widget, call `ui::tip` (or `ui::itemTip` with a format, in place
of `ImGui::SetItemTooltip`); when the code draws its own tooltip only while
hovered (a canvas naming what is under the mouse), call `ui::hasTip()` right
after the widget. A tooltip on a composite widget (InputInt's field and its
- and + buttons, three numbers in a row) covers every part inside it. A
demo's settings panel shown in the editor takes each row's tooltip from
`Section::tip(text)` after the row, else from the note right under it, else
says what kind of control it is. Docked panels' tabs, the entries of an open
combo or menu, and table headers are not counted. The hooks cost one branch per item while
the audit is off (`IMGUI_ENABLE_TEST_ENGINE`, khy/TooltipAudit.h).

## The UI tab (task 158-12)

The game's on-screen pages (menus, HUD, a script's card) are RmlUi
documents: **RML** says what is there (like HTML), **RCSS** how it looks
and where it sits (like CSS), and the game's Lua (`ui.text`, `ui.set`,
`hook.Add("UiClick", ...)`) or C++ fills and answers them. The **UI** tab
(Ctrl+Shift+U, beside Scene) shows all of it on the running game.

| Part | What it does |
|---|---|
| Screen | The toolbar's list: the frame takes the shape of a real screen (1920x1080 monitor, 1280x720, phone sideways 2400x1080 or upright 1080x2400, tablet, ultrawide, or fill the space) and the game lays its UI out for it at once, as on that screen. |
| Pages (left) | Every page open and its elements as a tree (`div#card.panel "Starter game"`); hidden pages and elements greyed. A page made by `ui.open` says which script opened it. |
| Frame (middle) | The game draws in the frame. Every visible element's box is outlined (toolbar ruler button), the one under the mouse lit with its name. Click picks the smallest element under the mouse. Drag the picked element to move it (it becomes `position: absolute`), its orange corner to size it; values are in dp (scale with the screen), snapped to 4 dp with the toolbar magnet (Ctrl flips). One undo step per drag. |
| Style (right) | The picked element's place, size, colours, font and more. Bright names are set on the element itself, grey ones come from the style sheet. Type a value and press Enter; empty takes the element's own value out. |
| Text | For an element that holds only text: what it says. |
| Add | Panel, Label, Button, Bar, Image, List: a new element inside the picked one (beside it when it can't hold others), with an id (`new-button-1`) so Save and scripts can reach it. |
| Source | The page's file with the element's line lit (found by its id), or the script that opened it. |
| Save (Ctrl+S) | Writes the changes into the `.rml` files as small edits (`khy/RmlPatch.h`): a style property in the element's `style=""`, its text, a new child before its parent's closing tag. The rest of the file stays as written. Changes to an element without an id, or to a page made in code or by `ui.open`, show at once but are not saved (the tab says so). |
| Reload styles / scripts | Read every style sheet again (F5 in the game), or run the scripts again so their pages are opened again from the files. |
| Show game UI | The eye button (also in the Scene toolbar, and View > Show or Hide Game UI): draw the pages or hide them to see the game alone. |

The engine's own pages are files now: `engine/ui/game_shell.rml` (the
title, settings and pause menus every game shares) and
`engine/ui/demo_panel.rml` (a demo's settings panel). A dev build reads
them from its own `runtime/ui/` copy (the build copies `engine/ui/*.rml` there whenever they change, so a program reads only its own
folders, R7), so Save and Reload work on them; a change saved in the editor lands in that copy: copy it back to `engine/ui/` to keep it, or the next
change to the source file overwrites it; a shipped game
carries a copy built into the program (`khy::uipages`, generated at
build time). `KHY_EDITOR_UI_PICK=<id>` picks an element at start
(pictures and tests); `KHY_EDITOR_UI_SCREEN=<n>` starts on the n-th screen of the list (4: phone upright). Either one starts the editor in the UI view.


### Layers, box model, kind of screen, values (task 75)

- **Layers** (top of the left column): the pages from the front one
  down. The eye shows or hides a page, the arrows bring it to the front
  or send it to the back. Inside a page, `z-index` orders its elements
  (shown under Box).
- **Box model** (toolbar toggle, on by default): the picked element's
  margin (orange), border (yellow), padding (green) and content (blue)
  drawn over the frame as a browser's dev tools draw them, and as numbers
  in dp in the right column's **Box** diagram.
- **Kind of screen** (toolbar, next to the screen size): *As the game
  runs*, *Desktop*, *Phone* or *Console / TV*. The pages are laid out
  for that kind of screen at once (`Application::setUiProfile`): every
  body gets `khy-desktop`, `khy-phone` or `khy-console`, and the safe
  margin of that screen (phone 2.5%, TV 5%). *As the game runs* puts the
  game's own back. Lua reads it with `ui.profile()`.
- **Show a value** (right column, for an element that holds text): the
  values the page's code declared (`ui::Page::declare`, listed by
  `ui::pageValues()`), with their values now. Click one and `{{name}}`
  goes into the text, so a binding is picked, never typed; Save writes it
  into the .rml. A list or a group of fields is shown with `data-for`
  (greyed, with a tip).

Steps for pictures: `KHY_EDITOR_UI_PICK=<page>#<id>` (the id on one
page: `climb_hud#hint`; `<page>#@padded` picks the first shown element
with padding or a margin, so the box model's bands show), `ui.profile=phone` (desktop, console, game).
`tools/editor/ui_shots.sh` takes them on climb_race.

## The node graph view (phase 3)

The **Node Graph** tab in the middle shows a node graph (khy/NodeGraph.h):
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
checker and the Lua checker over it (khy/LuaCheck.h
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
`khy/EditorGraph.h`, tested in `tests/test_editor_graph.cpp`;
`EditorGraphUi.cpp` draws them.

Known limits of the graph view:

- Variables and your own blocks' pins are edited in play-to-make for
  now (the view shows and uses them).
- Watching values flow along the wires while the game runs (the
  compiler's `trace` and `watch`) comes later.
- A recipe in a scene or block file saves as a copy; writing it back
  into that file comes with the scene editor.

### Material graphs (task 220b)

**New material graph** (on the empty Node Graph page, or in the picker) opens a graph whose nodes are patterns,
colours and maths instead of Lua: noise, cells, bricks, checker, colour ramp, mix, maths, remap, into one **Material**
output (colour, roughness, metallic, height, bump, glow, and what it is *made of*, a 220 material id). The node search
lists only these while it is open, and the checker under the canvas speaks for them (M001 to M008).

- **Show look** (where *Show Lua* is for a logic graph) shows the colour map moved half a tile (a seam would show in the middle), a lit ball wearing every
  map and the normal map, baked small every time the graph changes.
- **Save** writes `materials/<name>.matgraph.json` and bakes it at 512 x 512 into `materials/<name>/`: five PNGs, a
  `.mtl` any `.obj` can use, and `preview.obj`. **In this game** lists `*.matgraph.json` files with the other graphs.

The nodes, the files and the Lua side (`matgraph.bake`) are in [MATERIAL_GRAPH.md](MATERIAL_GRAPH.md).

## The Animation and State Machine panels (phase 3)

Two panels in the bottom panel (View > Animation, View > State Machine,
or the command palette), so the game stays in view above them while
they show what drives it. **Taller panel** (the square at the top right
of each, or *Toggle Taller Bottom Panel*) makes the bottom panel about
half the window. The Clip Viewer does this once by itself when its
timeline has no room for the fix lanes and the swing curve (a 1080p
window); the button puts it back.

### Animation

The picker lists every animation player there is now:

- the ones a game names (the starter game's body is **Player**): a game
  that owns an `AnimPlayer` adds it with `khy::watch::add` or a
  `khy::watch::Scope` member (`khy/LiveWatch.h`);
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

**Check motion** (the beaker in the toolbar, for a body that has a motion
check: the starter game's **Player** and every game copied from it) checks
the body every frame while the game plays: a joint past a person's range,
an arm or a held item inside the body, a hand off its grip, the balance
(the body over its feet), both feet up without a jump, twitches. A box
under the toolbar shows the report as it grows: PASS or FAIL, then one
line per body part with how often, the worst amount and the setting to
tune (engine/src/animation/procedural/README.md, *The motion verifier*).
Walk, run, jump and carry things, then read it. Off writes the report to
the log; on again starts a fresh one.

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
(`khy::watch::add`). The machine is drawn as boxes:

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

Wheel zooms, right or middle drag pans, **F** fits (with the mouse over the
machine; elsewhere F flies the scene camera to the pick). While a saved
machine is open for editing, **Ctrl+Z**, **Ctrl+Y** (or Ctrl+Shift+Z) and
**Ctrl+S** undo, redo and save it. Click a state or an
arrow: the inspector shows it (path, kind, start child, history, clip,
tags, its transitions out; or an arrow's from, to and what it waits
for). Double-click a state (or right-click, *Go to this state*) puts
the machine there, as `fsm.go` would: its enter and exit functions run.

On the right, **Send an event** has a button per event the machine
knows; the ones an active state listens to are lit. **Blackboard**
shows its values.

#### Saved machines: edit and save (158-36)

Below the running machines the picker lists the game's saved ones, `animation/*.fsm.json` in the game folder (the format
`khy::fsm::Definition::fromJson` reads, see `docs/SCRIPTING.md`), and **New machine**. A saved machine does not run here; it is
drawn the same way and edited:

- **Add a state** puts it inside the picked state (or at the top level with none picked); **Add a transition** goes from the
  picked state (or from any state) to the state in the list, on the event you type (empty: it fires by itself after 1 second).
- Pick a state: **Rename** (every arrow and start state that named it follows), **Set clip** (the animation it plays on
  entering), **Start here**, **Runs its children at once**, **Tags** (a name and a text the game reads, such as `ui` = `menu`;
  the machine itself ignores them), **Delete state** (with what is inside it and its arrows).
- **Drag from one state onto another** to draw a new arrow between them (158-36b). Its event is the target's name in lower
  case (`Patrol` gives `patrol`, then `patrol2`), and it is picked so you can rename it at once.
- Pick an arrow: **Event** (empty: it fires by itself as soon as its condition holds, so it needs one), **Only when**: a
  **Value** the machine holds (`fsm.set`) that **is true**, **is false** or compares (`== != < <= > >=`) with what you type
  (`30`, `0.5`, `true`, `[1, 2, 3]` or text), a named **Condition** (`fsm.condition`), **After** some seconds in the state it
  leaves, and **Internal** (to a state inside it: the outer one is not left). Every part you fill in has to hold. **Set
  condition** saves them; **Delete transition** removes the arrow.
- Every change is checked by building the machine; one that would break it (a name twice, an arrow to a state that is gone, the
  last state removed) is refused with the reason in red and changes nothing. **Undo** and **Redo** walk the changes.
- **Save** writes the file (name first, states and transitions last, readable); **Revert** reads it again. Opening another
  machine while this one has unsaved changes is refused.

The core (`khy/MachineDoc.h`) has no ImGui and is tested in `tests/test_machine_doc.cpp`. For pictures:
`KHY_EDITOR_MACHINE_DOC=/tmp/guard.fsm.json KHY_EDITOR_MACHINE_STEP=new,add,kid,transition,rename,anim,pick,save`
(`open` instead of `new` loads the file as it is; `show:rival` picks the running machine named like that)
does those edits one every 10 frames; 158-36b adds the steps `guard` (health < 30 for 0.5 s on the second arrow), `tag`,
`drag` (draws an arrow from Rest being dragged onto Defend), `drop` (makes it) and `arrow` (picks the second arrow).

#### Layers and behaviours (G158)

A state that names an animation layer (`docs/STATE_MACHINES.md` "Layers") shows a badge with it (`layer 1  spine_01  90%`)
under its title. On a running machine with a model, a bar under the badge shows the layer's weight on the model right now, so
a layer fading in and out can be watched. A state that runs a behaviour tree shows the tree's name, and while it runs its last
answer, coloured like the Behaviour panel (amber running, green success, red failure).

The side panel of a running machine lists **Animation layers** (each layered state, its settings and its live weight) and
**Behaviours** (each state's tree, its last answer, and **Open**, which shows that tree live in the Behaviour panel with its
pause, step and blackboard). In a saved machine, a picked state has an **Animation layer** section (**Its own layer**, the
**Layer** number, the **Bones** it moves, **Weight**, **Additive**, then **Set layer**) and a **Behaviour** box (**Set
behaviour**). Both are checked edits with undo, like the rest. Picture steps: `layer:<state>:<index>:<bone>`,
`behaviour:<state>:<tree>` and `pick:<state>`.

`KHY_EDITOR_ANIM=Player` and `KHY_EDITOR_MACHINE=guard` open the panel
with the first player or machine whose name has that in it, as soon as
it exists; `KHY_EDITOR_TALL=1` starts with the taller panel.

The rows, the mixer axis and plane, the event log, the box layout, the
arrows and the transition labels are in `khy/EditorAnim.h` and
`khy/EditorMachine.h`, tested in `tests/test_editor_anim.cpp` and
`tests/test_editor_machine.cpp`; `EditorAnimUi.cpp` and
`EditorMachineUi.cpp` draw them.

Known limits:

- They watch and drive what runs; editing a definition (adding a state,
  moving an arrow) is done in its script for now.
- Preview of a clip on a character the game animates every frame is
  taken back by the game at once; Freeze plus scrubbing works on any. The
  clip viewer (below) plays any clip on the character itself.

## Source Control: history and Git (G151)

Every project has a history, with or without Git, as VS Code's Source Control shows it. The Git icon on the left bar
opens it, and the number on the icon is how many files changed. **New project** has a **Use Git** switch.

- **Git on** (the project has a `.git`): the branch (switch, or **New branch**), your changes with their lines added in
  green and removed in red (click one to open it), a message box and **Commit all**, and the history. The status bar
  shows the branch and the +/- line counts; click it to open the panel.
- **Git off**: nothing is lost anyway. Every save keeps the file's old version, and a **restore point** keeps the whole
  project (the History panel puts any of them back). The panel shows what changed since the last restore point, saves a
  new one with a name, and **Turn on Git** makes the project a Git repository with one first commit (a `.gitignore`
  keeps the engine's `.khy/` folder out; its history stays). When the editor closes with changes since the last restore
  point, it keeps one called "When the editor closed".
- **Unsaved code** (Git on or off): edits in the Code view that were not saved when the editor closed are kept in
  `.khy/unsaved/`, never written into the files. On the next open the panel lists them under "Not saved when the
  editor closed" (and the icon counts them): **Open** puts the edits back in the Code view, still unsaved, so you can
  look and Save; **Discard** lets them go.

**Git waits until you open the panel.** A project's `.git` folder can hold settings that make Git start programs, so opening a
project never runs Git on it: the branch and the counts show once you open Source Control on that project. File watchers, hooks
and outside diff programs named by the project stay off after that too; a commit made here runs no hooks. A project whose own
Git settings start another program (a filter, a merge driver, a signing program; Git LFS as `git lfs install` writes it is
fine), or point Git at a folder outside the project, is refused: the panel names the setting. If it is yours, put it in your
own settings with `git config --global`.

It then reads the project again every 15 seconds and after each action. Ideas from VS Code, GitHub Desktop and Theo's
T3 Code (not their code).

## The Motion Recorder: what code does to a pose

View > Motion Recorder is the animation viewer for procedural motion (legs placed by code, look-at, IK), which a clip
preview cannot show because it only happens while the game runs. It works like Unreal's Rewind Debugger:

1. Pick the character in the scene and press **Record** (or the command *Motion Recorder: Record*).
2. Play (Ctrl+G) and do the thing to look at: turn round fast, run, jump. The last 2 to 30 seconds are kept.
3. Press **Stop**. The game slows to a crawl and the character shows the recorded frame: drag the frame slider, step
   with the arrows, or play it again at 0.05x to 1x. Fly round it with the free camera.

The scene draws that frame's skeleton (orange) and each foot's path (blue). The graph shows, per frame, how far the
bones were pulled out of their own length in %: a healthy pose stays near 0, and legs that turn to noodles are peaks.
**Worst frame** jumps to the biggest one, and the bone furthest out is drawn red and named. **Done** gives the
character back to the game.

A second graph shows **clipping**: how deep a limb went into another part of the body on each frame, with the same
check as the Animation Studio (below). **Worst clipping** jumps to the deepest one, and the two parts that meet are
drawn red in the scene and named.

## The Animation Studio (G157)

The Animation view's **Animation Studio** panel (View > Animation Studio) is where you look at animations safely,
like Unreal's Persona or Unity's Animation window preview:

- **Character**: pick a character in the scene, or open a file in the library and press **Stage**. A *copy* stands
  a metre and a half beside the game's character, so nothing the game uses is changed. **Isolate** hides everything
  else, **Frame** flies the free camera to it, **Clear** takes it away (closing the panel does too).
- **Library**: every `.fbx`, `.glb` and `.gltf` in the project and the engine's `assets/` folders, animation files
  first, with a search box. Open a file to see its bones and clips.
- **Play any clip on the copy.** Click a clip: when the file has the same skeleton (bones matched by name) it plays
  as made; otherwise it is retargeted onto the copy (khy/AnimRig.h `matchBones` and `retargetAnimations`, the
  retarget proof demo's code). The panel says how many bones matched and lists the ones left at rest, so a
  half-working retarget shows. **Match rest pose** turns the arms and legs from the source's rest pose (a T-pose) to
  the copy's (an A-pose) first.
- **Used by the game**: the clips on the copy that the game's scripts name, with the file and line (a quoted
  `"Punch_Jab"` in any `.lua` of the project). Picking one plays it at the speed that line asks for (`rate = 1.4`),
  as the game plays it: Chaos Buddies' slap lists `Punch_Jab` and `Punch_Cross` from `slap.lua`. **Read the scripts
  again** after a script changes. A library file's clips say "used:" too.
- **Player**: play, pause, one frame back or on, loop, speed 0.05x to 3x (Ctrl+click to type one), and a frame slider.
- **Clipping**: each frame of the clip is checked for limbs going into the body. The graph shows how deep, in
  centimetres; **Worst frame** jumps to the deepest; the parts that meet are named and
  drawn red in the scene. **Body parts** draws the capsules the check uses.
- **Open in the Clip Viewer** hands the clip, on the same copy, to the Clip Viewer for trims, bone fixes, joint limits
  and notes. They are saved by clip name in `editor_animation.json`, so a fix made on the copy (an arm turned over
  frames 3 to 7 of the slap's jab) is the game's too. **Motion Recorder** opens the recorder for what the game's code
  does to a pose.
- **The fixes play here too**: the copy plays the clip with the project's fixes and trims laid on, as the game does, so
  a fix made in the Clip Viewer shows in the Studio (and the clipping graph is measured with it).
- **Bones**: every bone of the playing copy is drawn as a line with a square at its middle and a ring at its tip. Click
  one and the Clip Viewer opens on the same copy, paused on the same frame, with that bone picked: its middle gives the
  turning rings, its tip aims it. The same split as Unity's Animation window or Unreal's Persona: the Studio is where
  you look, the Clip Viewer is where a clip is keyed.
- **Fixes strip**: under the clipping graph, a row per fixed bone with its fixes as bars (solid: the whole fix; faded:
  easing in and out) and the playhead. Click a bar to open that fix in the Clip Viewer; click elsewhere on the strip to
  scrub.
- **Bones**: under the pose points, a list of the body's bones indented by depth, with the picked one in orange and
  "(turned)" beside the ones you turned. Click a row to pick that bone and fly the camera to it (the target button
  beside the name does it again). Picking in the scene scrolls the list to the bone. In the scene, **E** shows the
  rotation rings on the picked bone and **W** drags its tip; a click on a joint ring picks the bone that starts there,
  so the ring at the wrist turns the hand on itself. A hint beside the bone says which key does what.
- **Events**: under the fixes strip, a lane with the clip's animation events as diamonds (Unity's animation events,
  Unreal's anim notifies): "footstep_l" where the left foot lands, "hit" where the fist arrives. Type a name (or pick a
  common one from the arrow) and press **Add event** to put one on the playhead's frame, or double-click the lane to put
  one there. Drag a diamond to move it; click one to pick it, then rename it, type its frame or **Delete event** under
  the lane. Each change is one undo step. While the clip plays, the name of each event it passes lights up beside the
  heading. Events are kept by clip name in `editor_animation.json` with the fixes (**Save** beside the buttons, or
  Ctrl+S), and fire in game for every model and player that plays a clip of that name: a script hears them with the
  `AnimEvent` hook (`e.name`, `e.clip`), the same as `models.event` and `anim.event`. A trim moves the lane with it; an
  event trimmed away stays in the file but doesn't fire.
- **Holding: the game's tools** (Kees 2026-12-06: see where the hand goes when a tool is equipped and what its idle
  pose is): the Holding tab lists every thing the game's `interactions.json` knows as held (tagged `tool`, `weapon`
  or `holdable`, or with a grab point). **Hold on the copy** loads the picked tool and puts it in the copy's hand on
  its grab point, so you pose the arm (Keep still while held, Arm pose while held) while a clip plays; Let go removes
  that copy again. **Try on the player** has the game's player take it (`player.hold` with its grab point). Under the
  arm pose, **Carried at rest** (low with the arm hanging or up in front, rest tilt, hand, one or both hands, support,
  weight) and **Worn when the hands are needed** (right hip, left hip or back, swing, spring, damping, how far it
  swings, tilt out, belt loop) set the thing's `"carry"` and `"worn"` in `interactions.json`. Greyed values are the
  game's own (its script's `player.hold` and `player.holster` options); drag one to set it, the arrow
  gives it back. The player re-reads them a few times a second, so a change shows on it while the game runs; each
  change is one undo step and **Save interactions** (Ctrl+S) keeps them. While the player wears it on a hip, the
  scene shows a handle at the thing's top (Move tool, W): drag it up, down, in or out and Loop below top and Out from
  hip follow, so you place where it hangs by eye. `KHY_EDITOR_HOLD=<asset>` opens this tab with the asset in the
  copy's hand (for pictures); `KHY_EDITOR_HOLD=<asset>@player` also has the player hold it and wear it on the right hip.
  With `KHY_EDITOR_HOLD_CLIP=<clip>` the copy plays that clip paused at frame 0, isolated, the held thing picked with its
  grab point on the gizmo (Interactions tab); moving the grab point re-hangs the thing on the hand at once.
  **Place it in the hand** (Holding tab): **Move it with the gizmo** makes the held thing's gizmo the only handle in the
  scene (no bone rings, pose points or other picked items take the drag, even with the Select tool) until **Done
  moving**; the thing follows the drag on the same frame.
  The Assets view's Asset panel has the same two buttons under **See it held** for the picked model (E10).
- **Pose on a thing**: pick a vehicle, chair or box in the scene and press **Use the picked thing**: the copy sits on
  it with the same solve as `player.ride` (khy/RiderPose.h), hips on the `seat`, hands and feet on `hand_l`/`hand_r`
  and `foot_l`/`foot_r`, elbows and knees bent toward the optional `elbow_*`/`knee_*` points. Each point says whether
  it is set on this thing, a first guess from the vehicle's parts, or worked out; click one to put it on the thing and
  move it with the gizmo (the copy follows), then **Save interactions** (or Ctrl+S) writes `interactions.json`, which
  every copy of the thing and the game's rider use. The AI or a guess makes the first pose; you refine it here, as in
  Unreal's Control Rig or the grip editor. **Sitting clip** picks the clip the body sits in on this thing from the
  body's own clips; it is kept on the seat (`"clip"` in `interactions.json`). Left on Default, the rider uses the
  first of `Driving_Loop`, `Sitting_Idle_Loop` the body has (`RiderRig::kDefaultSitClips`).
- **Bone rotation, with the mouse only**: while posing, the scene view shows every pose point as a green dot (filled:
  set on the thing; a ring: worked out) and every bone of the skeleton, whatever skeleton it is, as a lilac line from
  its joint to its tip, with a square at its middle and a ring at its tip. Click a dot to put that point on the gizmo
  (Move drags it, Rotate turns it). Click a bone's square to turn the bone about its joint with the rings, or its tip
  ring to drag the tip: the bone turns about its joint to point there. One system for every bone (a spine, a hand, a
  finger, a tail): each turn is kept as a `bone:<bone>` shape on the thing (kind Use, `bone` the canonical bone name,
  `rotation` the turn), on top of the sitting clip; a bone the reach solves (an upper arm, a forearm, a thigh, a shin)
  is turned after the reach. Every drag is one undo step (Ctrl+Z), adding a shape too; Save interactions keeps them.
  The game's own UI (its HUD, the template's guide card) draws over the scene and can cover the body: **Hide the
  game's UI** in the section hides it (as the scene toolbar's eye does) and **Show the game's UI** brings it back.
  Like Unreal's Control Rig and Blender's pose mode: bones as lines, joints you grab, the reach solves the rest.
- **Interaction scene**: next to **Plain stage**, it makes a scene of the thing's own,
  `scenes/interaction_<thing>.scene.json`: the thing where it stands and the game's start in front of it (on its
  `stand` when it has one), facing it, and opens it (the open scene asks to be saved first). A thing a script places is
  in every scene already, so its scene gets only the start. Play (F5) there to try it in the game; with the cookbook's
  `interaction_try.lua` in the game's scripts, J plays the thing's next animation, V its parts' motions, C a blow of
  each impact point on stone and U lists its key poses. A scene made before is opened as it is.
- **Moves between key poses**: the in-betweens plan each hand's way round the body with the same body check the
  clipping report uses (a detour out past a thigh, tried in several directions), so a hand goes round rather than
  through it. Standing at low grips the body hinges at the hips first (up to 60
  degrees, the hips going back) and bends the knees only for what that cannot reach, with the feet flat when it stands
  still. An impact point's row tries one blow on a test piece you set (**Try on**: material, thickness, size; the
  editor's own, not saved) and **Look at it** flies the camera close to the point.

The clipping check (khy/BodyClipping.h) builds a capsule per bone from the character's skin: the segment to the
child bone, and the distance most of that bone's vertices lie from it. Neighbours in the skeleton never count, and
two parts that already touch at rest (an arm hanging against the side) count only for overlapping more than that.
It is the capsule body Unreal's Physics Asset editor and Unity's Ragdoll Wizard build, and the closest points between
two capsules are from Ericson's *Real-Time Collision Detection* (5.1.9).

## The clip viewer (phase 3)

The **Clip Viewer** tab in the bottom panel shows a character's clips one
frame at a time, on the character itself, where it stands in the game
and in the game's light. It is for finding what looks wrong in a clip,
noting where, and fixing it without touching the clip's file.

**The clips.** On the left, the ones the game uses come first: the clips
its scripts and its code name (a quoted name the game's clip lookup would
turn into that clip: `"Walk_Loop"`, `'Jump_Start'`), and the ones seen
playing on the character while the editor watched. Hover a clip for where
the game names it (file and line), its length, and its notes and fixes. The
game's files are the scripts folder and, when it is a game's own folder
(it has a `game.json` or `CMakeLists.txt`), the folder above it with the
game's C++; `KHY_EDITOR_SOURCE=dir1:dir2` adds more. **Look again** after
changing a script.

**Playing it.** Pick a clip: the character takes its pose (*On the
character*; off gives it back to the game). Space plays and pauses, the
arrow keys step a frame, Home and End go to the ends, the large number
is the frame shown and the last one (frames count from 0). **Speed** plays
it slower here only, **Loop** starts again at the end, **Mirror** plays it
on the other side (left and right swap). **Original** shows the clip as
made, without its trim, fixes and held limits, to compare.

**The timeline.** Click or drag anywhere on it to go to a frame. The
ruler has the checker's ticks (red past a limit, orange a jump). Under it
are the notes as flags (red: it looks wrong here), a lane per fixed bone
with its fixes as bars (the slopes are the eases), and a curve: with a
bone picked, how far it points away from its rest direction (swing, lime)
and how far it is turned about itself (twist, periwinkle) through the
whole clip, its limits dashed and the frames past them red; with none
picked, how much the whole body turns each frame, so a pop shows as a
spike. **[** and **]** (or the buttons) trim the clip to start or end at
the frame shown; the teal ends of the trim can be dragged, and the frames
left out are shaded. *Play inside the trim* loops only the kept part.

**The bones.** With **Bones** on, the skeleton is drawn over the model in
the scene view: left bones cyan, right magenta, the middle lime, a bone
past its limit red, the picked one orange with its own x, y and z axes
(red, green, blue). Hover a joint for its name, click it to pick it. The
**Bones** tab on the right has the skeleton as a tree. Each row has an **eye**
(hide that bone's line and joint in the view; the character still moves it) and
a **lock** (a click in the view passes over that joint, so the small bones round
it are easier to hit), as the Scene tree's rows have (G774, for this session).
An angle mark on a row means its joint limit holds it in the game.

**A bone in the inspector.** How far it is turned on this frame against
its limit, as bars; its **joint limit** (swing and twist in degrees from
the rest pose) and *Hold in game*: on, the game keeps the bone inside the
limit on every clip; off, the checker only flags it. Bones without a limit
of their own have a person's range by their name (a lower arm 160 and
120, a thigh 155 and 70; the root and pelvis are free); the real UAL1
clips stay inside these (`tests/test_anim_edits.cpp`).

**Fixes.** *Fix it here* adds a fix on the picked bone around the frame
shown: it turns the bone (degrees about its own x, y and z) and can move
it, over a frame range, eased in and out, on top of the clip. Drag the
numbers and the character shows it at once; *here* sets the range from
the frame shown; *On* off compares. The game plays it at once too.

**Turning a bone by hand (task 54).** The picked bone has rings in the
scene view (red, green and blue about its own x, y and z, the white one
about the view). Drag one and the bone turns: the clip stops on the frame
shown, the fix that is whole on that frame takes the turn, or a new one is
made there (5 frames, eased 3 in and 3 out), and the numbers follow. Ctrl
turns in 5 degree steps. The whole drag is one undo step. The rings show on
the character as the game plays it (not on *Original* or *Mirror*), and
the model's own handles wait while they are up. Step for pictures and
tests: `clip.turn=z:40` turns the picked bone as a drag of its blue ring
does (`tools/editor/clip_shots.sh`, on the starter game's Player).

**Motion warping (task 46b).** A clip the game warps (the starter game's
SafetyVault and its mantles, through `khy/MotionWarp.h`) gets lanes on the
timeline: **warp** with its windows (the frames where the path is bent to
the obstacle), and one lane per limb for its contacts ("hand_l holds").
The scene view draws the warped path, the window ends with their names and
the contact rings. Drag a bar's end to move it; the **Warp** tab has the
same frames as numbers, and *Back to the game's* drops the changes. They
are saved with the clip's edits (`editor_animation.json`, `warpWindows`
and `warpContacts`) and the game uses them at once, the next vault or
mantle already. A clip the game warps nothing for offers *Find vault
windows* (its own pelvis path, looking for a rise and fall) and *Add a
window by hand*. Steps: `clip.warp=find`, and `clip.warp=<name>:<from>-<to>`
sets (or adds) a window in frames (`tools/editor/warp_shots.sh`).

**Notes.** The **Notes** tab adds a note on the frame shown ("left elbow
cracks"); *Looks wrong here* makes it red. Click a note to go there; the
inspector edits it.

**The checker.** The **Check** tab lists the frames where a bone goes
past its limit (once per run of frames, at the worst) and where a bone
turns far more in one frame than in the frames around it (a jump: at
least 30 degrees, and 3.5 times its neighbours, so a fast swing that
speeds up and slows down is not one). It runs again whenever the clip or
the edits change; **Every clip** checks them all and lists the ones with
findings. Click a finding to go to its frame and bone.

**Where it goes.** Notes, trims, fixes and limits are kept in
`editor_animation.json` in the scripts folder (the disk in the panel, or
Ctrl+S with the rest) and every change is one undo step. The game reads
the file when it starts (`ScriptModule`), and lays the edits over the
clips as it samples them (`khy/AnimEdits.h`, `AnimationSet::setClipLayer`):
the clip files never change, a trim changes the clip's length and root
travel, and held limits apply to every clip. Clips are kept by name and
bones by name, so the edits follow the clips wherever the game loads
them: players a game names with its set and rig
(`khy::watch::add(name, player, instance, &set, &rig)`, as the starter
game's `PlayerBody` does) and every model's clips in `ModelModule`.

```json
{ "version": 1,
  "clips": { "Armature|Sword_Attack": {
      "trim": [4, 42],
      "marks": [ { "frame": 12, "text": "right arm snaps forward", "problem": true } ],
      "fixes": [ { "bone": "upperarm_r", "from": 10, "to": 14, "easeIn": 3, "easeOut": 4, "turn": [0, 0, -20] } ] } },
  "limits": { "upperarm_r": { "swing": 60, "twist": 110, "enforce": false } } }
```

The usage scan, model-space bones, mirroring and joint picking are in
`khy/EditorClip.h` (`tests/test_editor_clip.cpp`); the edits, layers and
checker in `khy/AnimEdits.h` (`tests/test_anim_edits.cpp`);
`EditorClipUi.cpp` draws.

Known limits:

- The viewer poses the character with its own bones (no game IK or foot
  placement on top), so the clip shows as made.
- Plain clips a model plays without an AnimPlayer (`playAnimation`) don't
  get the edits; players do.
- Mirror shows only in the viewer: a game plays a mirrored clip by adding
  one (`ModelModule::addAnimations` with `mirrorAnimation`).

### The Matching tab (46d)

While a motion matcher runs (`anim.match`, or `khy::watch::add` with a
`khy::mm::Matcher`, [MOTION_MATCHING.md](MOTION_MATCHING.md)), the side has
a **Matching** tab. It is read only and shows the matcher that poses the
picked character (else the first):

- how many frames it can pick from, its searches and jumps, and the clip
  and time it plays;
- the last search: jumped or stayed, its cost, and the cost split into foot
  positions, foot velocities, hip velocity, path ahead and facing ahead (a
  long bar is what fits worst);
- a view from above: the character near the bottom facing up, the path the
  game asks for (orange, a third, two thirds and one second ahead, with the
  facing at each), the picked clip's own path (green) and its feet (blue);
- the closest frames of the last search, with their cost.

`KHY_EDITOR_CLIP_TAB=matching` opens it; `tools/editor/match_shots.sh` makes
its pictures from the cookbook's `motion_matching.lua`.

## The Lighting panel (phase 3)

The **Lighting** tab in the bottom panel (`view.lighting`) is the
scene's look in one place, live, the way a lighting artist works:

- **The moods** (left): every mood the game can use, each with its sky in
  miniature as the screen would show it (its own exposure and look) and
  its sun on it. Click one to switch the scene to it; unsaved changes ask
  first.
- **The sky dome** (middle): the sky seen from above like a map, north
  up and east right, straight overhead in the middle and the horizon on
  the ring, with 30 and 60 degree rings. The sun sits where it stands:
  **drag it** to move the light (Shift keeps its height). The fill light,
  the moon, stars and clouds show when there are any, and a lilac wedge
  is where the camera looks, so "the sun behind the house" is easy.
- **Sun and fill** (beside the dome): where the sun stands, how high, how
  strong and its colour; the fill light; exposure; and a grey card in sun
  and in shade, so the contrast between them shows at a glance.
- **The day** (under the dome): the clock's 24 hours as a strip in the
  sky's colours, the sun's height as a line (yellow by day, periwinkle at
  night), sunrise and sunset. Turn the clock on, run or stop it, and drag
  on the strip to set the hour; day length, sunrise, sunset, the noon sun
  and the moon's phase beside it.
- **Sky** (right): a photo (an HDR sky, with brightness and turn) or
  colours (straight up, the horizon, the ground, the haze band, the sun's
  disc, size and glow); whether the sky fills the shadows, how strongly
  and with how much of its colour. A strip shows the sky from the horizon
  up towards the sun.
- **Fog**: thickness, how fast it thins upward, its height, the most it
  hides, its glow towards the sun, its colour (from the sky or its own).
  Under it how far the camera sees, a plot of how much it hides with
  distance (level and 10 degrees up) and its thickness by height.
- **Colour**: the tone curve (live only); the five looks, each shown on a
  strip of colours; slope, offset and power per channel (red, green and
  blue bars) and saturation; a LUT. A plot shows the response per channel
  against the plain curve, and a chart shows skin, sky, foliage and greys
  without and with the look.
- **Life**: how alive the sky is (twinkle, star colours, the Milky Way,
  meteors, clouds that change, light in them, their shadows, the sunset
  glow, 3D clouds). Live only: **Copy as Lua** gives the `sky.life{...}`
  line for the game's script.

Every swatch goes through the game's own tone curve, exposure, look and
LUT (`khy::toneMapCpu`), so it shows what the screen shows. **Before**
shows the mood as its file has it, to compare. The disk (or Ctrl+S) saves
the mood's changes to the game's own copy (see "Edits and saving"); the
other button keeps it under a new name. Every change is one undo step (a
drag is one).

The dome, fog, screen colour and day sums are in `khy/EditorLook.h`
(`tests/test_editor_look.cpp`, which also checks the mood file it
saves); `EditorLookUi.cpp` draws.

Known limits:

- The tone curve, the sky's life and the clock are the game's (set in
  code); the panel changes them live but doesn't save them.
- The dome shows the sky without its sun disc (the sun is drawn on it),
  and clouds as a veil, not their shapes.
- While the clock runs, it moves the sun: the dome's sun can't be dragged
  then (set the hour on the strip).

### The Weather view

The panel's **Weather** view is the weather over the mood
(`khy/ScriptWeather.h`, `weather.*` in Lua), live:

- **The types** (left): every weather type the game knows (the engine's
  ten and any it defined), each with a glyph and small bars for what it
  brings (clouds, rain, snow, fog, wind, lightning). Click one to change
  to it over the seconds set under the list (every number blends, so
  rain builds up). **Random** on the top line lets it change by itself,
  waiting between the two times set there.
- **The last two minutes** (middle): graphs of the clouds, the rain and
  snow that fall, how far one can see, the wind, the temperature, how
  wet and how white the ground is, each lightning flash and the sunlight
  let through. Hover them for the values then. They follow the weather's
  own time, so they wait while the game is paused.
- **Wind and lightning** (right): a map round the camera, north up as on
  the sky dome, rings every 2 km. The arrow is the wind now (longer when
  stronger), the dot on the rim where it was set to blow: drag on the map
  to turn it (Shift: 45 degree steps). Strikes show where they fell and
  fade over half a minute; hover one for its distance and when its
  thunder came. **Strike now** makes one.
- **A type's numbers**: the picked type's clouds, rain, snow, fog, wind,
  gusts, warmth, lightning, sunlight, sky light and colour. On the
  weather now they show at once (`Weather::retuneType`). Under them the
  ground: how wet and white it is now, the day's range of warmth, and
  how fast it soaks, dries, whitens and melts.

A game that runs no weather can be given one here (**Start it here**, or
click a type) to try them; **Stop** gives the light back. The weather is
the game's, so nothing here is saved: **Copy as Lua** gives the
`weather.define{...}`, `weather.wind(...)` and `weather.set(...)` (or
`weather.random(...)`) lines for its script. The graphs' history is
`khy::editor::WeatherHistory` (tested); `EditorWeatherUi.cpp` draws.

The map follows the sky dome: north is -z, and `khy::Weather` counts bearings the
same way (0 = north, 90 = east, as the sun's azimuth; task 55), so a wind of 0
degrees blows towards the map's north.

### The Lights view

The **Lights** view is every light in the scene in one table:

- where each comes from: the mood (the sun and fill, saved with it), the
  clock (it moves the sun), a script's `light.point` (Save keeps edits)
  or the game's code (live only);
- its colour as the screen shows it (half its light on a grey card,
  through the tone curve, exposure and look), strength, reach and
  shadows;
- **Here**: how much it lights the spot the camera is at, against the
  brightest there. Sort by it to find which lights matter in a spot.

A row picks the light: the inspector shows all of it and the scene
view's handles move it (double-click flies there); the picked lamp's
reach is drawn as three rings. **On** switches a light off and on (one
undo step), **shadows** a lamp's six-sided shadow, and the eye shows a
light alone to see what it does (**All lights back** puts the others
back). The line on top says what the engine has room for: 16 key lights,
the many lights (clustered, no shadows) and four point shadows.

### The Bounce light view

The **Bounce light** view is the light that comes back off things:

- **On screen**: screen-space GI (`khy/ScreenGi.h`) on or off for now
  (the player's setting decides at start), its directions, steps, reach
  and thickness, and the old horizon-only way to compare.
- **Probes**: the light probe grid (`khy/LightProbes.h`): whether lit
  surfaces use it, probe visibility (no leaks through walls), how much
  glowing materials light it. **Bake** in a box (**Fit the level** puts
  it round the static bodies) with a spacing, rays, bounces and albedo;
  bake again by itself when the scene changes; **Live** keeps relighting
  it, **Instant** relights the whole grid every frame (instant bounce).
  **Save** writes `probes/<name>.kkprobes` for `probes.load(name)`;
  **Copy as Lua** gives the `probes.bake{...}` line. While the view shows,
  the probes are drawn in the scene view, each coloured by the light it
  holds towards the camera, with their box.
- **Portals**: the light portals (`khy/LightPortals.h`) and how much of
  the open sky is left inside their rooms (the leak). Pick one to set its
  tint and strength in the inspector and move it (with its room) with the
  handles. They are drawn in the scene view: the opening, which way the
  light comes in, and the room's box.

These are live: the game's script (or the player's settings) sets them
when it starts, except the probes saved with **Save**.

### The scene tree: finding things and groups

- **Picking something anywhere** (in the scene view, Search, a panel)
  opens the groups it is in, scrolls its row to the middle of the tree
  and outlines it for a moment. The picked row is always listed,
  even in a group past its first 400 rows. Each group and each folder
  lists its first 400, and a folder's number counts all that are in it.
- **Groups (folders).** Copies of one model file fold under the file's
  name by themselves (two or more, with no group of their own). A game
  names groups in code: `models.group(inst, "Trees")` or
  `models.spawn(m, { pos = p, group = "Town/Shop 3" })` (slashes nest),
  C++ `ModelModule::setGroup`. In the editor, right-click a model: **Put
  in group** picks a group this game has or makes a new one, **Take out of
  group** puts it back (one undo step each). For models a script placed,
  Save keeps it in `editor_placed.json` ("groups"); for the game's own C++
  models it lasts until the game stops (set it in code to keep it).
  Folders start closed; the kind groups (Lights, Models...) start open.
  Collapse all closes both.
- Every row has the same slots: the arrow, the icon (centred in its own
  space, so wide and narrow icons line up), then the name, cut before the
  eye button when it is long.

## Effects, sounds, scripts and events (task 158)

Every demo and game opens in the editor (F2, or `KHY_EDITOR=1`), and the
scene tree shows how it is made, not only its models and lights:

| Group | What a row is | In the scene view |
|---|---|---|
| **Effects** | A particle effect playing now, whoever started it: a script's `fx.start`, a demo's own C++, a gun's flash. The row says the effect and who made it ("campfire #1 (ParticlesDemo)"). A row marked "fading" has stopped sending out particles; it stays until its last particle is gone. | A marker: **green** emits until the game stops it, **amber** plays once, **grey** has stopped and is fading out. |
| **Particle pools** | A pool of particles a module made: what effects play into, and what code sprays smoke and sparks into directly. | Pick it: a box round every particle in the air. |
| **Sounds** | A sound playing now, by its file ("night_crickets.flac #1"); sounds the engine makes itself (impacts, footsteps) by their kind. | A speaker marker with a ring that grows with how loud it reaches you. |
| **Scripts** | A Lua file of the game. | |
| **Events** | A hook event that ran or has a listener ("Think", "Hit", a game's own). | |

What you can do with them:

- **See when an effect starts and ends.** The inspector's State says
  "emitting, until the game stops it", "playing once: emits 0.4 s more,
  last particle gone in about 2.1 s" or "stopped: last particle gone in
  about 1.2 s"; the Timing section has the numbers.
- **Move** an effect or a sound with the Move tool (W), or type its
  position. The game may move it again: an effect that follows a torch.
- **Change an effect** while it plays: each layer (a burst or a stream of
  one kind of particle) has its kind, burst size, stream rate, speeds,
  spread, sizes, growth, life, colour, opacity, drag, rise and turbulence.
  A change applies at once everywhere that effect plays in this game.
  **Save for this game** keeps the changed effects' layer numbers in
  `editor_effects.json` next to the game's scripts: from the next run on,
  every library lays them over the effect of that name, editor open or not,
  and again when the game loads that effect anew (curves, onDeath and
  trails stay as the game made them; `ParticleLibrary::setEdits`). A game
  with no scripts has no folder to save to: **Copy as YAML** puts the
  effect with your changes on the clipboard, to paste into the game's
  effects file ([docs/PARTICLE_EFFECTS.md](PARTICLE_EFFECTS.md)).
- **Play again** plays the effect once more at the same place (to see its
  burst again); **Stop** stops it emitting, or stops a sound.
- **A script** shows what it made (models, lights, bodies, sounds,
  effects, each in its own group), its time per frame, every event it
  listens to with the line its function starts on, and its timers (when
  each fires next). **Open the file** opens it in your text editor; save it
  and the game reloads it. **Reload** runs it again from its file.
- **An event** shows what it means, how many times it ran since the start,
  and every script listening to it, with the line.
- **A sound's volume** can be changed while it plays (live only: the code
  that plays it sets it again the next time).
- **Meshes**: what a module builds and draws itself, with no model file:
  cloth, the water and ice of the water demo, a melting block, terrain
  chunks, batches of balls (drops, sparks, debris). Each row says who draws
  it, how (lit, see-through, cloth, its own material), its triangles and
  where it is; click it in the scene view to pick it (only where nothing
  else is hit: their boxes are big). A liquid (water, lava, molten metal)
  also has its look, live: smoothing, smoothing passes, clear water, how
  much colour a metre of water takes out, deep colour, bending. A demo can
  name its meshes: `khy::editor::watch::name(mesh.get(), "Flag")` (the
  cloth, water and melt demos do).
- **Soft and breakable**: every soft body of the physics module (FEMFX:
  jelly, rubber, breakable walls and their pieces), with what it is made of
  (density, stiffness, the strain it breaks and dents at), its pieces and
  whether it moves. Click it in the scene view; **Kick up** and **Put to
  sleep** try it out live. Also every **breakable** on the Jolt physics
  (`khy::ScriptBreakables`: breakable.* without FEMFX, the destruction
  demo's walls, frames and streets: who made it, pieces, parts broken off,
  material, asleep) and every **melting block** a module adds with
  `khy::editor::watch::addMelt(volume, "block")` (how much is still
  solid, cells falling, the grid). Sets of breakables list themselves.
- The sparkle button on the scene toolbar (Scene: Toggle Effect and Sound
  Markers) hides or shows the markers. Markers (lamps too) fade out from
  25 m and are gone at 45 m, so a town's hundred lamps don't bury the view;
  a picked one always shows, and only markers you can see take clicks.

### Demo settings

A demo's own settings panel (`DemoPanelModule`) would cover the scene
view, so while the editor is open it steps aside and the same rows show as
a tab beside the inspector, named like the panel ("Crowds"): sliders,
choices, toggles and buttons on the same values, live text lines and
notes. Closing the editor brings the panel back. Panels a module opens in
ImGui (the Scripts window) are docked once a run with Problems, even where
an earlier run's layout left them floating; drag one out to keep it there
for the run. The frame rate readout moves into the scene view.

How it finds them: every `khy::ParticleLibrary`, `khy::ParticleEffects`,
`khy::DynamicMeshRenderer`, `khy::SphereImpostorRenderer` and
`khy::FluidSurfaceRenderer` lists itself while it lives (`khy/EditorWatch.h`), named after the module
whose code made it (Application runs each module call inside an
`editor::watch::OwnerScope`), so a demo's C++ needs no editor code. Sounds
come from the mixer's voices (`AudioMixer::activeSounds`: each carries its
`SoundBuffer`, whose `name` is the file `AudioModule::loadSound` read).
Scripts, hooks, timers and event counts come from `ScriptVM::listing()`.
Developer builds only; a shipping build has none of it.

### The audit: every demo in the editor

`KHY_EDITOR_DUMP=file[:frame]` writes what the scene tree lists at that
frame (120 by default) as text: whether the editor is open, the count per
group, every row, and the first values of each effect, sound, script,
event and light. `tools/editor/audit_demos.sh [BIN_DIR] [OUT_DIR]` runs
every demo and game that way with the editor open and writes, per program,
the dump, a picture of the editor and the log, and a table of them all in
`report.md` (`KHY_AUDIT_FRAMES`, `KHY_WINDOW`).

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
  that opens the picker, a list, or words to type (the change counts when
  the field is left). Read-only positions and directions show the same bars;
- a reset arrow when it differs from where it started (for the mood: the
  mood file's value);
- one undo step per drag ("Sun: Height").

| Selection | Sections |
|---|---|
| Camera | position, looks at, field of view, near, far, distance |
| Mood | name and file, exposure, tone curve, ambient, sun, fill light, fog, colour grade |
| Sun / fill light | from, height, colour, strength; shadows; which way the light goes |
| Light | on, position or direction, colour, strength, range, point shadows |
| Model | position, turn or rotation, scale, tint, shown; file, size, copy, **group** (typed, kept by Save for a script's model), made by; **Model file** (meshes, triangles, materials, bones, clips) and **Drawn** (level of detail now, texture, face shapes) (task 54). Then **Animation** (what plays on each layer: state, time, weight; the player's values; how many clips; **Open in Animation**), **State machine** (machines a script made with `model =` or `thing =` this copy, the state each is in; **Open in State Machine**) and **Scripts** (the script and spawn that placed it, the events that script hooks; **Show the script**). A model the game's C++ placed says so. |
| Soft body | what it is made of (pieces, triangles, density, stiffness, breaks at, dents at), moving or asleep, where and how big; **Kick up** throws it up at 4 m/s, **Put to sleep** stops it |
| Breakable / melting block | who made it, pieces (held by the world), parts broken off, material, asleep; a melting block's solid share, falling cells and grid; where and how big |
| Physics body | how it moves, centre, half size, velocity, spin, mass (read only) |
| Probes, portal, module | what each has; module: panel shown, start order, needs |
| Effect | the effect, who started it, whether it still emits and when its last particle is gone; where it plays, which way, size, amount; every layer's burst, rate, speeds, sizes, life, colour, opacity, drag, rise, turbulence |
| Particle pool | who made it, particles in the air, room for, GPU-born, how many of each kind |
| Sound | its file, kind, who played it; where, volume, loops, how far through; loudness now, distance, reach, through walls |
| Script | its file, loaded, time per frame, what it made; the hooks it listens to and its timers, with their lines |
| Event | what it means, how often it ran, who listens (script and line) |

The values come from one list of properties per kind
(`EditorModule::props`, khy/EditorProps.h), with what it means, its unit
and range: the same list feeds the inspector, the text dump (`inspect`)
and the tests.


## The Town layout panel (G899 follow-up)

View > Town layout edits a town's houses where the game reads them: its layout file
(`levels/<name>.layout.json`, `house.layout`). Each lot is a row (building, homes, seed, place, turn); the lots'
grounds are drawn in the scene view, a click on one picks it and the scene's gizmo moves it and turns it about up.
Add, Copy, Delete, New seed and the fields change the file in memory, each one undo step; Save writes it and Save
and rebuild runs the game's scripts again so the town is built from it. See docs/SCENES.md "A town's houses".

## The Paths panel (G781)

View > Paths draws roads, dirt tracks and pavements as curves over the scene: **+ New path** (or right-click the
ground > **Start a path here**), then click the ground point by point (near the line: a point in between; Esc stops).
Drag a point, its two curve handles (cyan) or its width knob (yellow); Del deletes the picked point; each change is one
undo step. **Bake road** makes a solid road model in the scene (`paths/<scene>_<path>.obj`, an exact collider), and
**Level the ground** flattens the terrain under it (a terrain edit). Kind **street** adds a pavement and kerb each side;
**Bake all roads** joins roads that meet (the narrower gives way, no overlap); **Along it** places rows of any Assets
model (lamps, fences) along the path as ordinary scene models. Kind **stream** is flowing water along the path (**Dig
the bed** sinks it in), kind **wall** bakes a retaining wall; **Tags** mark paths for scripts (`spline.paths("ai_road")`). The paths are kept beside the scene
(`paths/<scene>.paths.json`) and Save writes them with it; scripts read them with `spline.path`. See docs/PATHS.md.

## The Terrain panel (task 63)

Where: View menu, Terrain (command `view.terrain`), or the command palette. It lists nothing until the game's scripts have made land with `terrain.create` (docs/TERRAIN.md); the biomes game (`./khy game biomes`) is the one to try.

What it does: a brush for the land. Pick a mode, then hold the left mouse button over the land in the scene view. A ring shows the reach (outer) and the half-strength core (inner); its colour tells the mode.

| Mode | What it does |
|---|---|
| Raise / Lower | Moves the ground up or down: strength x raise speed (m/s) at the middle, fading to nothing at the rim. Ctrl swaps the two while you hold it. |
| Smooth | Evens the ground out. |
| Flatten | Levels the ground to the height under the first spot of the stroke (the `level` box shows it and can be typed over). |
| Paint | Puts down one of the terrain's four ground layers (named as `terrain.create{layers = ...}` names them). |
| Cut hole / Fill hole | Opens a gap (a cave mouth) or closes it again. |

Keys: `[` and `]` make the brush smaller and bigger. With **Brush on** unticked the scene view picks things again; while it is on, a click works the land and does not pick.

Undo: one stroke (press to release) is one undo step, `Ctrl+Z` / `Ctrl+Y` or the Undo and Redo buttons. Each step keeps only the rectangle of samples it touched (`Terrain::copyPatch` and `putPatch`).

Saving: Save terrain (or the editor's normal Save) writes `terrain_editor.kkterrain` in the game's folder. The next run `terrain.create` puts it on top of the land it makes when the size, sample count and place are the same; otherwise it is ignored. Delete the file to go back to what the script makes.

In code: `khy::applyBrush(terrain, brush, at, seconds)` and `khy::rayTerrain(terrain, origin, direction, maxDistance, hit)` (khy/TerrainBrush.h) are the editor's own calls; a game may use them too. After changing a terrain a script owns, call `ScriptTerrain::edited(rect)` so chunks, scattered things and collision follow.

Test hook (for pictures): `KHY_EDITOR_TERRAIN=mode:x:z:radius[:strength[:layer]],...` makes those strokes by itself once the land exists, opens the panel and leaves the ring on the last one. The words `undo`, `redo` and `save` may stand among the strokes (`raise:0:0:20:1,undo` shows the stroke taken back), and `closeup` (or `closeup:top`) puts the free camera close on the land the strokes touched, so the change fills the picture. Example: `KHY_EDITOR=1 KHY_EDITOR_VIEW=top:60 KHY_EDITOR_TERRAIN="raise:0:0:20:1,paint:30:10:15:1:2,cuthole:-30:-20:6,flatten:-20:30:12:1" ./khy game biomes`.

Live link (19 Dec, for checks without the mouse): `command terrain.brush=cuthole:x:z:radius[:strength[:layer]]` makes one stroke the same way (raise, lower, smooth, flatten, paint, cuthole, fillhole; one undo step), and `command terrain.save` keeps the work.

### The Terrain row: how the land was made

A land a script made shows in the Scene tree as **Terrain (made by look.lua)**, with a mountain icon and the orange script mark (a click on the mark opens that script). Pick the row and the Inspector's **Terrain generator** section shows how it was made: Place (its middle), Size, Detail, Mountain height, Seed, Hill width, Layers of detail, Roughness, Ridged, Island, Flat middle (and its height), Mountain rim, Flat, Rock on slopes. Change one and the land is made again a moment later (the script that made it runs again; nothing else in the level does). The reset arrow goes back to the script's own number. **Made by look.lua** opens the script at its `terrain.create` line; **Make again** makes it now.

Where the change is kept: with the scene (`editor_placed.json` "terrain", Save), laid over the script's numbers the next time `terrain.create` runs. A game that keeps the land's settings in its own data says so with `terrain.create{..., from = "data/land.json#/town1"}`: the section then shows that file's values at that pointer (the Game data rows, saved in the file at once) and the game makes its land again when it reads them. A new place, size or detail is a new land, so brush work saved for the old one is left off.

Delete on this row does not take the land away (there would be nothing to stand on): it opens the Terrain panel for Cut hole, and says to use Size for a smaller land.

A click on the ground in the Scene view picks this row (the ray meets the land itself, after everything standing on it). The land's chunk meshes are not listed on their own (they used to show as a loose "Mesh 10 (Scripts, own material)" that Delete and the eye could not change). The eye on this row hides the whole land for this run (the chunks made later too); it still holds things up, and the status line says so. Ctrl+Z shows it again.

Live link: `command terrain.set=size:300` (`pos` takes `x,y,z`; one undo step), `command terrain.clear=size` (or `all`), `command terrain.remake`.

## The Timeline panel (task 64)

Where: View menu, Timeline (command `view.timeline`). It lists the timelines the game's scripts made with `timeline.create` or `timeline.load` (docs/TIMELINE.md); the biomes game loads a flyover from `scripts/timelines/flyover.json`, so `./khy game biomes` has one to open.

The track view: a ruler across the top, then one row for each track (its keys are diamonds), a row of events, a row of markers, and a row for each span and clip. The orange line is the playhead.

| Do | What happens |
|---|---|
| Click or drag on the ruler | Scrubs (snapped to a frame at 30 per second; hold Alt for no snap). The game's `timeline.bind` functions get the values at that time, so the scene follows. |
| Play, Pause, Stop | Play the timeline in the running game. |
| Drag a key, event, marker, span or clip | Moves it in time (a span or clip moves with its end). |
| Double-click a track row | A new key there, with the value the track has at that time. |
| Delete key | Removes the selected thing. |
| Mouse wheel / middle drag | Zoom and scroll the time axis. |
| Fields under the view | Time, value (number, vector, rotation or colour), ease, event name and data, span and clip times, speed, loop; muted and additive for a track. |
| Add track, Event, Marker | Add at the playhead (target, property and kind are the boxes beside the button). |
| Key camera / Record | Key the game camera (tracks `camera.position` and `camera.target`) at the playhead; Record does it every quarter second while the timeline plays, so you fly the camera in play and edit the keys afterwards. |
| Length, wrap | The timeline's length and once / loop / pingpong. |
| Save timeline | Writes the JSON back to the file `timeline.load` read, or `timelines/timeline<id>.json` in the game's scripts folder for one made in Lua. The editor's normal Save does it too. |
| Render to video | Writes `renders/timeline<id>/shots.txt` in the game's folder (one picture a frame, fixed 30 fps) and shows the command line: `KHY_EDITOR=1 KHY_EDITOR_TIMELINE=<id>:0:play KHY_FIXED_DT=30 KHY_SHOTS=@<plan> ...` and the ffmpeg line that makes the mp4. |

Every change is one undo step (a drag is one step, Record is one step). Undo puts the timeline back as it was (`Timeline::copyDataFrom`) and the game sees the values again. The edit calls are on `khy::Timeline`: `removeKey`, `removeTrack`, `moveKey`, `moveEvent`, `moveMarker`, `eventAt`, `markerAt`, `spanAt`, `clipAt`; the editor's list and transport are on `ScriptTimeline` (`ids`, `seek`, `play`, `pause`, `stop`, `save`).

Test steps (nobody has to click): `KHY_EDITOR_TIMELINE_STEPS=step,step,...` runs one step every 15 frames through the same calls the mouse uses: `select:T:I`, `dragkey:T:I:seconds`, `addkey:T:seconds`, `deletekey:T:I`, `event:seconds:name`, `marker:seconds:name`, `keycamera`, `record:frames`, `undo`, `redo`, `scrub:seconds`, `save`, `render` (T = track number, I = key number, both from 0). Example: `KHY_EDITOR_TIMELINE_STEPS="select:0:1,dragkey:0:1:5,event:3:boom,undo"`.

Test hook (for pictures): `KHY_EDITOR_TIMELINE=<id>[:<seconds>[:play][:select]]` opens the panel on that timeline, scrubbed to that time (or playing; `:select` picks the second key of the first track). Example: `KHY_EDITOR=1 KHY_EDITOR_TIMELINE=1:6 ./khy game biomes`.

## The Behaviour panel (task 65)

Where: View menu, Behaviour (command `view.behaviour`). It lists the behaviour trees the game's scripts made with `bt.create` (docs/AI.md "Behaviour trees"); the biomes game runs a small ranger tree (rest when tired, otherwise patrol), so `./khy game biomes` has one to open.

What it shows: the tree as boxes from left to right, a line to each child. A box is a node: its type and detail (`sequence 1/2`), and under it its name (the `label` in the script) or, with no name, what it last answered. The colour says what it last answered: green success, red failure, amber running (the line into a running node is thicker), grey not run yet. A white border is the selected node. Click a node to select it; drag to pan, wheel to zoom, Fit shows it all.

What you can do:

| Do | What happens |
|---|---|
| Pause / Resume | A paused tree answers the script's `bt.tick` with its last answer and runs nothing, so you can read the nodes. |
| Step | Lets the next `bt.tick` through once, then pauses again. |
| Copy text | The tree as indented text with each node's last answer (what `bt.describe` prints). |
| Name field | Renames the selected node (undo works). |
| Blackboard list | Every key the nodes share, with its value: tick a bool, type a number or text, drag a vector; x forgets the key; the Set row adds one. Each change is one undo step. |

The structure itself (which nodes, in which order) is written in the script: a leaf is a Lua function and cannot be drawn as data. Change the script and the next run shows the new tree.

Engine calls: `ScriptBehavior::ids`, `sourceOf`, `setFrozen`, `frozen`, `step`; `ScriptModule::behaviors()`.

Test steps (nobody has to click): `KHY_EDITOR_BEHAVIOUR=<id>` opens the panel on that tree; `KHY_EDITOR_BEHAVIOUR_STEPS=step,step,...` runs one step every 15 frames: `select:1.2` (child numbers from the root, `select:root` for the root), `rename:1:name`, `set:key:value` (a number, true, false or text), `erase:key`, `freeze`, `thaw`, `step`, `copy`, `fit`, `undo`, `redo`. Example: `KHY_EDITOR=1 KHY_EDITOR_BEHAVIOUR=1 KHY_EDITOR_BEHAVIOUR_STEPS="select:1,rename:1:rest-first,set:stamina:3,freeze,undo" ./khy game biomes`.

## The World panel (task 72)

Scene view, bottom tab "World". It shows the streamed world a game's scripts made with `world.stream` (docs/SCENES.md "Streaming a big world") from above, one square per cell: grey unloaded, amber loading, green loaded, red failed. Over it, every focus (the camera, the player, your own) is a white dot with a blue ring (the load radius) and an orange ring (the unload radius).

- **Pick cells**: click one, drag a box, Shift adds; *Pick all* and *None*. Hover a cell for its state, distance, layer, pin and force.
- **Load regions**: *Force load* loads the picked cells from anywhere (a blue frame); *Release* gives the decision back to distance. *Make region* keeps the picked cells under a name; the region's checkbox loads and releases them together.
- **Pin** keeps picked cells loaded once they are in (a white dot).
- **Data layers**: type a name and *Put in layer*; each layer gets a checkbox, and switched off it keeps all its cells unloaded whatever the distance, pin or force (a crossed, darker square). A game sets them with `layer = "name"` on cells or on a grid and `world.layer(name, on)`.
- **Your own focus**: right-click the map to put a focus there and watch the cells load and unload around it; *Remove my focus* takes it away.
- **Undo**: every pick-and-act is one undo step. **Save** writes `world_editor.json` in the game's scripts folder (layers, which are off, pins, forces, regions); the panel puts it back when it opens.

Test steps (nobody has to click): `KHY_EDITOR_WORLD_STEPS=step,step,...` runs one step every 10 frames through the same calls the mouse uses: `focus:x:z`, `unfocus`, `pick:x0:z0:x1:z1` (metres: every cell the box touches), `none`, `force`, `release`, `pin`, `unpin`, `layer:name`, `layeroff:name`, `layeron:name`, `region:name`, `regionload:name`, `regionrelease:name`, `save`, `load`, `undo`, `redo`, `controls:on|off`, `fit`. Example: `KHY_WINDOW=1700x1300 KHY_EDITOR=1 KHY_EDITOR_WORLD_STEPS="focus:0:0,pick:128:-64:256:0,force,pick:0:0:64:64,layer:props,layeroff:props,fit" ./khy game biomes` (biomes now has a small empty streamed world to open; a *save* step writes world_editor.json into its scripts folder, so delete that after).

- **HLOD**: a script says what a cell holds with `world.contents(cell, {{asset = "SM_Wall", pos = Vec(x, y, z), yaw = 90, scale = 1}, ...})` (the list only; the cell's own load function still spawns things). Pick cells, name the stand-in, set *keep* (the share of triangles that stays) and press *Bake HLOD*: every model the picked cells hold, placed where it stands, is merged into one mesh (parts with the same material become one part), simplified with meshoptimizer and written as `hlod/<name>.obj` (+ .mtl) in the game's scripts folder. The stand-in shows in the scene (checkbox to hide, *Frame* to look at it) and the panel says how many triangles it went from and to. Skinned models are left out. Save keeps the bake list in `world_editor.json`.

Stream budget: the *Stream budget* section (title shows loaded, loading and held-back cells) sets the load radius, the unload radius, a **budget** (the most cells loaded or loading at once, `StreamConfig::maxLoaded`; the nearest load first, the rest wait and get an orange frame on the map; forced and persistent cells ignore it, and `ready()` does not wait for held cells), loads at once and starts per update, live. It also shows the models in the loaded cells and how long loads take (last and slowest). Save keeps the settings in `world_editor.json` ("stream"). Steps: `budget:N`, `loadradius:m`, `streamopen`.

The *atlas* checkbox next to *colours* bakes the textures into one atlas picture (`hlod/<name>_atlas.png`, next to the OBJ) instead of colours; it wins over *colours*. Hook steps for it: `hlod:name[:keep[:atlas]]` bakes the picked cells, `hlodshow:name`, `hlodhide:name`, `hlodframe:name` (free camera on it; also on a stand-in the game's `world.hlod` shows, framed on its cells), `hlodsolo:name` (the editor's focus goes, the cells unload, only the stand-in shows, camera on it). A bake is saved to `world_editor.json` at once (with its bounds), and every step reads that file first, so `hlodshow` works in a fresh run. A `world.hlod` model `scripts/...` is found in the scripts folder even when `KHY_SCRIPTS_DIR` points elsewhere.

The *colours* box bakes every texture to its average colour (a stand-in then needs no texture; parts that end up the same colour join). *Copy Lua* copies the `world.hlod { ... }` line that draws the stand-in in the game (docs/SCENES.md "HLOD"): it is shown while the cells are not all loaded and a focus is within `distance` metres of them, and hidden when they are all in. The game logs each show and hide.

Not yet: atlas cells for alpha cut-out materials (they keep their own parts).

## The 2D panel (task 67)

Scene view, bottom tab "2D". It edits the tilemaps a game's scripts made with `twod.tilemap` and `twod.tiled`, on a flat map where each tile is a coloured square (the colour is the tile's number; the number shows when you zoom in). The game view above shows the same change live.

- **Start from nothing** (a game with no tilemap yet): the panel opens with two sections, **Tile picture** (pick a picture of the project, say the tile size in pixels, see it cut up, **Add tile picture**) and **New tilemap** (name, tile picture, width, height, tile size, **Make tilemap**), then **Dungeon** (seed, rooms, size, enemies per room, coins, floor and wall tile, **Make dungeon**: rooms and corridors, the start, the exit, enemies and coins; [TWO_D.md](TWO_D.md) "A whole dungeon from the panel"). They are kept in `twod_project.json` in the project folder by **Save** and made again on every run ([TWO_D.md](TWO_D.md) "Project tilemaps"). The same sections stay under **Tile pictures, tilemaps and dungeons** once a map exists.
- **Layer**: the box at the top lists every tilemap layer with its size and atlas.
- **Tools**: *paint* (left button paints, right button erases), *erase*, *fill* (floods the tiles of the same kind), *rect* (drag a box), *pick* (takes the tile under the mouse). Middle button drags the view, the wheel zooms, *Fit* shows the whole layer.
- **Palette**: one square per atlas cell; the picked tile has a white frame. **solid** says whether that tile stops bodies; one-way tiles show a white top line.
- **Marks**: lights (with their reach as a ring), sprites (a box) and occluders (a dot) the scripts made, shown over the map. Tick *marks* off to hide them.
- **Undo**: every stroke, fill, rectangle and solid change is one undo step.
- **Save** writes `tilemap_edits.json` in the game's scripts folder: every layer's tiles and solid flags, keyed by the script's file name and the layer's order in that script. The next run puts them back on the layer (when the layer's size still fits), so the Lua can stay as it is. Delete the file to go back to what the script makes.

Test steps (nobody has to click): `KHY_EDITOR_2D_STEPS=step,step,...` runs one step every 10 frames through the same calls the mouse uses: `layer:N` (the Nth layer), `tile:n`, `tool:paint|erase|fill|rect|pick`, `paint:x:y`, `erase:x:y`, `fill:x:y`, `rect:x1:y1:x2:y2` (cells, y up from the lower left), `solid:on|off` (for the picked tile), `shapebox:x1:y1:x2:y2`, `shapecircle:x:y:r`, `shapepoly:x_y:x_y:x_y`, `shapedel:N`, `ruleadd:p.p.p.p.p.p.p.p.p:out` (nine pattern numbers, -1 any, 0 empty, -2 not empty, the row above first), `ruleclear`, `rulesopen`, `rulesapply`, `rulessave`, `rulesload`, `lightmove:N:x:y`, `spritemove:N:x:y` (the Nth, from 0), `objsel:name`, `objmove:name:x:y` (cells), `objdel:name`, `objadd:name:x:y`, `marks:on|off`, `picture:on|off`, `controls:on|off` (off leaves the map alone in the window), `undo`, `redo`, `save`, `fit`. Example: `KHY_WINDOW=1700x1300 KHY_EDITOR=1 KHY_SCRIPTS_DIR=demos/two_d_demo/scripts KHY_EDITOR_2D_STEPS="layer:0,tile:4,rect:3:6:9:6,tile:2,rect:12:3:14:5,fit,controls:off" ./khy game starter_game` (a *save* step writes the file into that folder, so leave it out of runs on committed demos or delete the file after).

- **Picture**: on by default. Each tile and each palette square shows its cell of the atlas picture itself once the game has drawn the layer (`ScriptTwoD::tilePicture`, drawn with `gui::texture` and `DrawList::addImage`); tiles that don't stop bodies are faded. Before that, or when the picture can't be read, it shows the cell's average colour, and a cell with no picture a colour per tile number. Off shows the number colours. Step `picture:on|off`.

- **Objects** (Tiled object layers, `twod.tiled`): orange points, boxes and ellipses with their names (marks on). Tool *move*: drag an object, right button deletes it. Tool *add*: a click puts a point object (type `marker`) there. Each is one undo step. *Save* writes them to `tilemap_edits.json` ("objects": moved position, deleted, added); the next run of the game gets the edited list in `twod.tiled(...).objects` (moved `pos`, no deleted ones, the added ones with `type = "marker"` and empty `props`). The running game keeps what it already made from them.

- **Lights and sprites**: the *move* tool also drags a light or a sprite that follows no body (undo step). *Save* writes it to `tilemap_edits.json` ("marks": the Nth light or sprite a script made); the script's next run puts it there. A script that moves it every frame wins over the editor.

- **Auto-tile rules**: the *Auto-tile rules* section lists rules (`khy/AutoTile.h`, as in LDtk): nine squares for the 3x3 around a cell (click: any `*`, empty `.`, not empty `#`, the picked tile) and the tile to show. *Apply to layer* runs the rules over the picked layer and writes the result into its tiles (one undo step; apply paints, so keep a copy of the plain tiles if you want to repaint). *Save rules* / *Load rules* use `autotile_rules.json` in the game's scripts folder.

- **Physics shapes**: tool *shape* draws a static body of the 2D physics world: *box* (drag a corner to the opposite one), *circle* (drag out from the centre) or *polygon* (left button adds a point, right button closes it, 3 to 8 points); sizes snap to a quarter cell. They are green; the *move* tool drags one by its centre and the right button deletes it. Each is one undo step. *Save* writes them to `tilemap_edits.json` ("shapes"); every run of the game makes them again with the script's tilemaps (`khy::ScriptTwoD::shapes/addShape`), and bodies and rigid bodies collide with them.

Not yet: joints and sensors drawn in the panel, and shapes that follow a moving body.

## City streets (task 93)

Where: View menu, City Streets (command `view.city`). A top-down map of a city made of data ([CITY.md](CITY.md)); it starts empty, so paint something.

| Tool | Do |
|---|---|
| Population | Hold the left button to paint where people live (Shift erases). Roads grow only where there is enough. The brush and amount sliders are under the map. |
| Direction | Drag: streets under the brush turn to the way you drag (a quarter turn is the same direction). |
| Centre | Click to drop a centre roads grow from; Shift+click or right-click removes the nearest. |
| Road | Drag a node (white dot) to move it and watch the blocks and lots follow; drag on empty ground to add a road (kept when you Grow again); right-click a road to remove it. |
| Style | Click a block, then pick Auto, Residential, Shops, Mixed, Park or Work. |

Grow makes the roads from every centre; Clear roads keeps the ones you drew. The overlay box colours the map: population (orange), direction (blue ticks) or score (each block red to green: red has little within a walk, green has home, shop, work and park). Lots shows the plots. Spacing, min population, seed, lot size, walk and road width are on the sliders; the lot, walk and width ones remake the blocks at once. Save and Load use `city/<name>.json` in the game's scripts folder (the name box). Wheel zooms, middle drag pans, Fit shows it all. Every stroke, drag and button is one undo step.

Test steps (nobody has to click): `KHY_EDITOR_CITY_STEPS=step,step,...` runs one step every 10 frames through the same calls the mouse uses: `new:size`, `centre:x:z`, `pop:x:z:radius:amount`, `dir:x:z:radius:degrees`, `grow`, `seed:n`, `move:node:x:z`, `road:x1:z1:x2:z2`, `cut:x:z`, `style:x:z:Name`, `overlay:none|population|direction|score`, `lots:on|off`, `controls:on|off` (off leaves the map alone in the window), `tool:Name`, `save:name`, `load:name`, `undo`, `redo`, `fit`. Example: `KHY_EDITOR=1 KHY_EDITOR_CITY_STEPS="new:512,pop:0:0:150:1,pop:0:0:150:1,dir:0:0:120:20,centre:0:0,grow,style:0:0:Park,overlay:score,controls:off" ./khy game biomes`.

## The Cloth panel (task 47)

A bottom tab of the **Scene** view (the cloth icon): every cloth the game's physics worlds hold, live.
A game's own world is listed by itself; a module with its own world adds it with
`khy::watch::add("name", world)` (`./khy demo cloth_demo` does).

- **The list:** name and world, fabric preset, vertices, **State** (moving or asleep), **Pushed** (contacts the protection
  pass moved apart last step), **Undone** (crossings it put back) and **Clipping** (vertices inside a solid; 0 is the goal).
- **The picked cloth:** Reset (back to rest, tune kept), Revert (every number as first seen), Save, Copy as C++; marks in the scene
  view for pins (lilac), seams (teal) and clipping vertices (red rings); the protection level; then sliders for how it moves
  (stretch, shear, bend, density, damping, air drag, friction, thickness, max stretch, iterations), where it is (gravity, wind,
  back-stop) and how it looks (colour, roughness, sheen, weave, fuzz, specular). A slider retunes the cloth live without
  jumping it back to its rest pose, and one drag is one undo step.
- **Saving:** Ctrl+S (or Save) writes `editor_cloth.json` next to the game's scripts (a game with no scripts: its project folder). The game
  lays it over every cloth with that `ClothDesc::name`, editor open or not (`khy/ClothEdits.h`). A cloth with no name still
  tunes live but cannot be saved: the panel says so.
- **Opening it from a script or a test:** `KHY_EDITOR_CLOTH=<part of a name>` (or `1`) opens it and picks that cloth once it exists.
  `KHY_EDITOR_CLOTH_STEP=soft,stiff,reset,revert,undo,save,marks` then runs one step every 90 frames after the cloth is picked
  (softer or stiffer fabric, reset, revert, undo, save, all marks on): the PC job's screenshots.

Try it: `KHY_EDITOR=1 KHY_EDITOR_CLOTH=blanket KHY_EDITOR_CLOTH_STEP=marks,soft,reset ./khy demo cloth_demo` (the Bed scene).

## The Zones panel (task 98)

A bottom tab of the **Scene** view: every trigger area (`zone.add`, docs/ZONES.md) live. The list shows each zone's shape,
the script that made it (or "the editor"), how many things are inside and how many entered. **Draw** puts every zone in the
scene view as lines (green with something inside, blue empty, the picked one thick and named). Pick a zone to change its
shape, position, size, radius, height, turn and who counts while the game runs (the rows come from the zone's description,
`parts::zoneKind()` in docs/PARTS.md, drawn as the Things panel draws a part's fields); **Box, Sphere, Capsule** add one where the camera looks;
**Save** (Ctrl+S too) writes `zones.json` next to the scripts (zones made here, and places for a script's zones by name).
`KHY_EDITOR_ZONES=door` and `KHY_EDITOR_ZONES_STEP=add,sphere,capsule,next,move,grow,save` are the picture hooks.

## The Things panel (tasks 99-101)

A bottom tab of the **Scene** view: every thing and its parts (docs/PARTS.md). Pick a thing and each of its parts opens with
its fields **drawn from the part's own description**: a number with its range and unit, a switch, a colour, a list of words,
a vector, with the tooltip the description gives. There is no editor code per kind, so a kind a script registers with
`thing.register` has an inspector too. **Add a part** puts one on the thing (a door that also burns), the bin takes one off,
the query box shows only things that have all the named parts, and the footer shows how many bytes the thing costs on the
network. A zone part makes a real trigger area, a light part a light, a model part a model, all at the thing's transform.
Every edit is an undo step. **Save** (Ctrl+S too) writes `things.json`. `KHY_EDITOR_THINGS=1` and
`KHY_EDITOR_THINGS_STEP=demo,next,save` are the picture hooks.

## The Level panel (task 78)

A bottom tab of the **Scene** view: a blockout level (docs/LEVEL.md) in four views. **Top, Front, Side** are flat views with
a grid; click to place the shape chosen in the toolbar (Box, Wedge, Cylinder, Stairs, Player start, Light) snapped to the
**Grid**, click a shape to pick it, drag to move it, right-click to delete, wheel to zoom, middle drag to pan. **3D** shows the
same level from a corner, as the baked solid when **Solid** is on. **Cut** makes the next shape (or, in the side panel, the
picked one) carve its shape out of the brushes before it: a door, a window, a tunnel; cuts draw cyan. **Bake mesh** writes
the joined and carved level as `levels/<name>.obj` (158-39, docs/LEVEL.md). **Size**, **Floor** and **Depth** decide what the next click makes. The side panel edits the
picked shape and lists the **Problems**: a LEAK (the space around the player start is open to the outside), no player
start, a start inside a wall, an empty or duplicate brush, a brush off the grid, a cut that cuts nothing; shapes with an error are red.
An entity with a `model` value draws that model's outline in every view; drag a model from the **Assets** view onto a flat
view to place one, or press **Use <name>** in the side panel to give the picked entity the model picked in Assets. Entities
drag like shapes, and a value such as a fence line's `to` ("x y z") gets its own square to drag (docs/LEVEL.md).
**New** starts an empty level under a name no file has yet; **New** and **Open** ask first when this level has unsaved changes,
and undo brings back the level that was open, under its own name.
**Import .map** brings in a TrenchBroom map (brushes become the boxes that hold them). **Save** (Ctrl+S too) writes
`levels/<name>.level.json`; `blockout.read` loads it in a script. `KHY_EDITOR_LEVEL=1` and
`KHY_EDITOR_LEVEL_STEP=room,leak,post,door,window,open,problems,fix,save,bake,scene,extrude,edges,big,entity:<n>,import:<file>,level:<name>,pick:<words>,move:<dx dy dz>`
(entity:<n>: pick entity n; post: a round post; door, window: cuts in the wall the 3D view faces; open: roof off; bake: Bake
mesh; edges: Solid off; big: the panel floats over most of the window; level:<name>: open that level; pick:<words>: pick the
first entity whose class or a prop holds the words; move: move the picked entity by that many metres) are the picture and
test hooks. Chaos Buddies' base props (G552): `KHY_EDITOR=1 KHY_EDITOR_LEVEL=1 KHY_EDITOR_LEVEL_STEP="level:base,pick:pallet,move:2 0 0,save"`.

## The Wires panel (task 77)

A bottom tab of the **Scene** view: the scene's wires (docs/WIRES.md). A wire joins one thing's **output** to another thing's
**input** ("when `button` fires `onEnter`, send `door` the input `disable`"), with a delay and a once flag. A named zone is a
thing (outputs onEnter, onLeave; inputs enable, disable); scripts make more with `wire.thing{...}`. **Wire** adds one: pick the
thing and output, the thing and input from the lists (a wire to a thing that is not there is shown in yellow and waits).
Its rows come from the wire's description (`parts::wireKind()`, docs/PARTS.md).
**Test fire** fires the output now; the *Sent* column counts what each wire has sent. **Draw** puts a line with an arrow in
the scene view from each wire's thing to the one it drives (bright for a second after it sent). **Lua** shows the script
the wires mean. **Save** (Ctrl+S too) writes the wires into the scene file (`editor_placed.json`) with the placed models; they load again with the game. Wires a prefab carries show for each copy (the copy and its parts are things).
`KHY_EDITOR_WIRES=1` and `KHY_EDITOR_WIRES_STEP=zones,wire,fire,lua,save` are the picture hooks (`zones` makes zones called
button and door; `wire` joins them).

## The Docs panel (task 62)

A bottom tab in every view (Scene, Code, Graph, Procedural): the engine's Lua API and the cookbook, inside the editor.
Everything comes from the index built into the engine (`engine/api/khy_lua_api.json` and `khy_examples.json`, made by
`tools/api_index/`), so it works in any install with no files to find.

- **F1** (also *Help > Docs on This* in the palette): in the **Code** view, the name at the typing cursor (`play.spawn`,
  `timer.Create`, a hook like `Think`; a bare name that ends only one function works too). In the **Node Graph** view, the
  picked block: a call block opens its function, an event block its hook. A name the index doesn't know goes into the
  search box instead.
- **Functions:** every table, function and hook, searched by words (all of them must appear in the name, tip or docs;
  names that start with the words come first). **Back** returns to the entry before.
- **An entry** shows its signature, what it does, its parameters and what it returns, the errors it raises, an example
  with a Copy button, **Where it lives** (the engine source file and line: click to open it in the Code view at that
  line) and **Recipes that use it** (the cookbook script and line: click to open it).
- **Recipes:** the cookbook's tested scripts by chapter. Pick one for what it teaches, open the script or its chapter page
  (the Markdown preview with the pictures), and click any function it uses to read its docs.
- **Game** (G454): the open game's own design pages, so its plan lives in the project and not on another site. The list
  holds the game's notes (`README.md`, `IDEA.md`, `TASKS.md`...) and every Markdown page under its `docs/` folder, by
  title. The picked page shows with its pictures: a line that is only a picture (`![the shop](pics/shop.png)` or
  `<img src="pics/shop.png" alt="the shop">`) draws the file beside the page, as wide as the pane at most; a click shows
  it big. **Edit** opens the page in the Code view (the view follows each save); **Ask the assistant** puts a question
  about the page in the assistant's box. A game with no pages offers **Start docs/design.md**, a page with headings to
  fill in. The assistant reads the same pages with its `design` tool (list them, or find what they say about something)
  and its prompt tells it to read them before it builds a missing system. The Code view's Markdown preview and its
  Read mode draw the pictures the same way.
- Files open from the repository the editor runs in (`KHY_REPO` names another); an install without the sources shows the
  file greyed out, "not in this install".
- **Pictures and tests:** `KHY_EDITOR_DOCS=timer.Create` opens the panel on a function;
  `KHY_EDITOR_DOCS_STEP=recipes,functions,game,page:<file>,search:<words>,recipe,source,back` does one step every 60
  frames (`page:docs/design.md` picks the first design page whose path ends so).

## The Crowd panel (task 49)

A bottom tab of the **Scene** view (next to Cloth and Hair): every AI world and navmesh crowd a game lets the editor see, live.
A game adds one with `khy::watch::add("name", world)` (a `khy::watch::Scope` takes it off again); the script runtime adds its
own (`Scripts: ai`, `Scripts: crowd`) and the crowd demo adds its wild edge (`Wild edge`): `KHY_EDITOR_CROWD=wild ./khy demo crowd_demo`.

- **The sources:** name, kind (AI world or navmesh crowd), agents and how many are moving; under it the species count.
- **The agents** of the picked source: what each is doing, its speed and where it is, and (AI world) the need it feels most.
  A filter box narrows the list; pick one for its details.
- **The picked agent:** its needs as bars and, over the last minutes, graphs of every need and of the moods that were up
  (the same graph the Lighting panel uses for weather: `editor::ChannelHistory`, sampled while the game's clock runs).
- **In the scene view:** **Agents** draws every agent coloured by what it does, **Paths** the picked agent's path, goal and
  heading, **Places** the dens, water and food spots the animals use as rings with their kind (these are the spawn areas).
- **Step hooks:** `KHY_EDITOR_CROWD=<name>` opens the tab on the first source with that name; `KHY_EDITOR_CROWD_STEP=next,paths,places,agents,hide,show`
  does one every 90 frames (next agent, toggles) so the PC job can take pictures of each.

## The Hair panel (task 48)

A bottom tab of the **Scene** view (next to Cloth): every hair the game's physics worlds hold, live. A hair is one
`khy::HairDesc` (a head's guide strands, however many); `HairDesc::name` is what the list shows and what saved edits find it by.
A game's own world is listed by itself; a module with its own world adds it with `khy::watch::add("name", world)`
(the cloth demo's Hair scene does: `KHY_CLOTH_SCENE=Hair ./khy demo cloth_demo`).

- **The list:** name, style (the hair type), guides, points simulated, and State (moving or asleep).
- **The picked hair:** Settle (back to its rest pose, tune kept: watch it fall and settle with the new numbers), Revert (every
  number as first seen), Save, Copy as C++; **Strands** draws its guide strands in the scene view; a **Wind test** blows a steady
  wind along +X on its world while it is on (the world's own wind comes back when it goes off or the panel closes); then sliders
  for how the strands move (stretch, bend, root stiffness, density, damping, air drag, friction, thickness, hold, max stretch,
  iterations), where it is (gravity, wind) and the hair as a whole (volume, cohesion). A slider retunes the hair live
  without it falling back to its rest pose (`RigidWorld::retuneHair`), and one drag is one undo step.
- **Not here:** how the hair looks (colour, shine, curl, length) and its number of strands: the game draws from its description, and
  changing the strands means making the hair again.
- **Saving:** Ctrl+S (or Save) writes `editor_hair.json` next to the game's scripts (a game with no scripts: its project folder). The game lays
  it over every hair with that `HairDesc::name`, editor open or not (`khy/HairEdits.h`). A hair with no name tunes live but can't
  be saved: the panel says so.
- **Opening it from a script or a test:** `KHY_EDITOR_HAIR=<part of a name>` (or `1`) opens it and picks that hair once it exists.
  `KHY_EDITOR_HAIR_STEP=soft,stiff,wind,calm,reset,revert,undo,save,marks` then runs one step every 90 frames after the hair is
  picked (limper or stiffer strands, wind on and off, settle, revert, undo, save, strands drawn): the PC job's screenshots.

Try it: `KHY_CLOTH_SCENE=Hair KHY_EDITOR=1 KHY_EDITOR_HAIR=4c KHY_EDITOR_HAIR_STEP=soft,wind,calm ./khy demo cloth_demo`.

## On a controller (task 79)

A level can be built with a gamepad alone, and every step is also an
`editor.*` call, so the same tool can run inside a game for player
building. While the editor is open on the Scene view, touching a pad hands
it the scene view: the free camera turns on, a crosshair sits in the
middle, and a card at the bottom left lists what each button does now. The
game doesn't hear the pad meanwhile (its bindings read 0 and Start doesn't
open its pause menu); **Play** in the editor gives the pad back to the game.

| Button | Does | Lua |
|---|---|---|
| Left stick / right stick | fly / look (L3 held: four times faster); LT / RT down / up | `editor.camera{pos=, yaw=, pitch=}` (or `{pos=, look=}`: look at a point) |
| A | picks what the crosshair points at | `editor.select(inst)`, `editor.selected()` |
| Y | places the browser's model at the crosshair, on the surface, snapped; it is picked | `editor.placeHere([asset])`, `editor.add(asset, pos, yaw)` |
| D-pad Left / Right (nothing picked) | chooses the model Y places (RB: a pack at a time) | `editor.model(name or 1 / -1 [, byPack])` |
| D-pad (a model picked) | moves it one grid step away, back, left, right (from where you look) | `editor.move(inst, Vec(x, y, z))` |
| RB + D-pad | Up / Down raise and lower it a step; Left / Right turn it a turn step | `editor.move(inst, Vec(0, 0.5, 0))`, `editor.move(inst, Vec(), 15)` |
| X / LB | a copy beside it / down onto the surface under it | `editor.duplicate(inst)`, `editor.drop(inst)` |
| B / RB + B | lets go / deletes it | `editor.delete(inst)` |
| R3 | flies to the pick | `editor.run("scene.frame")` |
| View / RB + View | undo / redo | `editor.undo()`, `editor.redo()` |
| Menu | save | `editor.save()` |

The steps are the grid and turn steps of Preferences > Snap
(`editor.snap(metres, degrees)`). A held D-pad repeats, as a key does.

`tools/editor/build_level.lua` builds a small blockout room (floor tiles,
walls with a doorway, pillars, a ramp to a platform) with `editor.*` calls
only, from the blockout kit in `assets/blockout/` (a block, a floor tile, a
wall, a pillar and a ramp, plain .obj; Import them into a game first). Run
it from the console, `./khy live lua`, or the step `lua=<file>`.

For pictures and tests, `KHY_EDITOR_PAD="40:RX=0.6,70:Right=1,72:Right=0,76:Y=1,78:Y=0"`
plugs in a virtual pad that presses those controls at those frames
(buttons A B X Y LB RB Back Start L3 R3 Up Down Left Right, 1 down and 0
up; sticks and triggers LX LY RX RY LT RT). `tools/editor/pad_shots.sh`
takes the three proof pictures: the level built from Lua, the card, and a
level built with the pad alone.

## Edits and saving

Every edit is one undo step: **Ctrl+Z** undoes, **Ctrl+Y** (or
Ctrl+Shift+Z) redoes, and the arrows in the menu bar do the same and say
what they would undo. **Edit > Undo History** lists every step, newest on
top (what Ctrl+Z undoes next is marked); a click goes back, or forward, to
just after that step. The Terrain panel's strokes are steps in the same list;
the panel's own Undo and Redo take back only the land's steps (greyed, with
the step's name in the tip, when the next one is something else).
**Ctrl+S** (or the disk, or File > Save) saves everything: the open scene's
file (or `editor_placed.json` with no scene open), `interactions.json`, the
mood, the terrain, and what every other panel holds changed: the level, town
layout, 2D maps, city, streamed world, materials, sounds, effects, state
machine, game process, timelines, prefabs and so on (the one list is
`EditorModule::unsavedKinds`). When one of them can't be written the others
still are, and the message says which one failed. An orange dot means there is
something unsaved. Closing the window, Switch project and Restart now ask
about the same list, also during Play: the editor comes back to ask. A script
that calls `scene.switch` during Play doesn't cost you unsaved changes: the
scene you were editing comes back, with its undo steps, when the editor does.
Esc closes an open dropdown or menu, a whole chain of submenus at once (File > Open Scene > a level). The Assets
grid shows each model's pack under its name (Town, City...), so the same name from two packs reads apart. Put in group on one of several picked
models files them all; the Scene tree's filter also finds a group by name.

| What | Edits | Kept by Save |
|---|---|---|
| Models a script placed (`models.spawn`) | position, turn, scale, tint, visible | yes: `editor_placed.json` in the scripts folder |
| Groups (Put in group) | the folder a model is filed under in the scene tree | models a script placed: `editor_placed.json` ("groups"); others: until the game stops |
| Lights a script placed (`light.point`, `light.spot`) | position, colour, intensity, range, a spot's cone (G837) | yes: `editor_placed.json`, as `level.lua light#2` |
| The sun and fill light | in the look (they are the mood's) | with the mood |
| Lights C++ code set | colour, intensity, direction or position, range | no (live only) |
| Camera | position, looks at, field of view, near, far | not yet (live only) |
| Models C++ code placed | position, rotation, scale, tint, visible | no (live only) |
| Physics bodies | where they are and how they turn (scene view handles) | no (live only) |
| Look (the mood) | exposure, sun direction and height, sunlight, fill light, fog (and its colour), the sky (photo or colours), the colour look and LUT | yes: the mood, into the game's `moods/` folder |
| The tone curve, the sky's life (Lighting panel) | AgX / ACES / Reinhard / none; twinkle, meteors, clouds... | no (live only: the game sets them in code, `sky.life{...}`) |
| The clock (Lighting panel) | on, running, the hour, day length, sunrise, sunset, noon height, moon | no (live only: `clock.start{...}` in a script) |
| The weather (Lighting > Weather) | the weather now, random weather, types' numbers, wind, the ground, strikes | no (live only: Copy as Lua gives `weather.*` lines) |
| Lights on/off, shadows, alone (Lighting > Lights) | on, casts shadows | no (live only; the inspector's edits of a script's lamp are kept) |
| Bounce light (Lighting > Bounce light) | screen GI and its settings, probes used, visibility, glow, bake, live, instant; portals' leak, place, tint, strength | probes: Save writes `probes/<name>.kkprobes`; the rest live only |
| Clips (the clip viewer) | notes, trims, bone fixes, joint limits | yes: `editor_animation.json` in the scripts folder, played live at once |
| Effects playing (the Effects group) | where, which way, size, amount; the effect's layers | no (live only): Copy as YAML gives the effect with your changes, for the game's effects file |
| Sounds playing (the Sounds group) | where | no (live only) |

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

A game's or demo's own panel (the showcase's "Khymera Showcase", a
demo's settings) and a module's panel that opens later go in as tabs of
the bottom panel too (G706 + G908, `editor::panelSweepStep` in
`khy/EditorShell.h`):

- one that comes out of the layout again with no one dragging it is put
  back, at most 3 times a run;
- one you pull out by its tab, or float with the tab menu's "Float this
  panel", stays where you put it;
- when a panel waits for a bottom panel and there is none (Problems
  and Output floating on their own), the editor makes one under the game
  with Problems and Output in it, at most 3 times a run (log: "no bottom
  panel in the layout ...: made one under the game");
- the log says each step: "docked as a tab in the bottom panel", "came
  out of the layout with no one dragging it", "left where it is for this
  run", and, once for each reason, why a panel in sight is "not a tab of
  the layout yet".

To get the default layout back, use View > Layout > Reset, or the
`layout.reset` command.

The panels follow the window's size (task 150, `editor::fitPanels` in
`khy/EditorShell.h`). The side bar, the inspector and the bottom panel
keep a share of the window, not a number of pixels, so a layout made on
a 4K screen still fits a half-width window:

- the game view in the middle keeps at least half of the width; the side
  bar and the inspector share the rest, each at most 35% of the width;
  the side bar is at least 15 font sizes wide and the inspector 21, so
  its names and three numbers read whole;
- the bottom panel keeps its share of the height, between 6 font sizes
  and 60%;
- dragging a panel's edge sets its share, and the editor's settings
  (`prefs.json`: `panelLeft`, `panelRight`, `panelBottom`) keep it for
  the next start;
- a window too narrow for both side panels next to the game puts the
  inspector in as a tab beside the scene tree, and back on the right once
  the window is wide enough again (that change lays the panels out
  afresh, like Reset);
- a generic 1920 x 1080 screen fits every panel of the default layout
  readably, from 80% to 150% text size, also with an old layout's shares
  (G935, the test `EditorShell.EveryDefaultPanelReadsOnA1080pScreen`).
  When a window is too small for that, the editor's log says which panel
  and how much room it needs: "the default layout leaves a panel too
  small to read".

The taller-panel button (`view.tallPanel`) still decides the bottom
panel's height while it is on. A layout of your own that moves a panel
away from the side or the bottom of the game leaves that panel's size
alone.

The layout on screen is kept in `imgui.ini` next to the game. Layouts you
name go in your settings folder under `KreativeKompas/editor-layouts/`,
so every game can use them.


## Game panels (G497)

The editor's own panels stay general. A panel that only one game needs comes from that game, so the engine is not
rebuilt for it, and the panels it opens show under **View > Game Panels** (in the scene views; open or closed is kept
in prefs).

- **From Lua:** `editor.panel{ id = "weaponArts", title = "Weapon arts", tip = "...", settings = "arts", notes = { "..." },
  buttons = { "Reset poses" } }`. It lists the game settings (`tune.number`, `tune.flag`, `tune.text`) whose key is `arts` or
  starts with `arts.`, edited and saved as in the Inspector (tuning.json). Each button runs
  `hook.Add("EditorPanel", "my.id", function(id, button) ... end)`. Declaring it again replaces it; `editor.removePanel(id)`
  takes it away. It works in a game run too (nothing shows), so a script needs no editor check.
- **From C++** (the game's module or hot module): a class deriving from `khy::EditorPanel` (`khy/EditorPanels.h`) with
  `id()`, `title()`, `tip()` and `draw(Application&)` (gui:: and ui:: calls), given to `khy::registerEditorPanel()` in the
  module's `init()` and taken back with `khy::unregisterEditorPanel(id)` in its `shutdown()`. An exception in `draw()` is
  shown in the window instead of stopping the editor.
- **The editor's panels for one kind of game** show only in a project that ticks them in its **Game settings > Editor
  panels** (game.json `"editorPanels": ["weaponStyles"]`): **Weapon Styles** for fighting games with weapon style files
  (battle_test and the dungeon demo list it). Elsewhere it leaves the Animation tools, the View menu and the palette.

## Look, icons and tooltips (khy/EditorUi.h)

The developer UI uses the kk theme, with the colours for meaning listed
under "Colours" above:

- night and plum panels;
- violet fills with white text;
- lilac for small highlights (check marks, sliders, the selected tab's
  line);
- orange for icons only, never for text.

Text is Inter by default (Settings > Text face), with Noto Sans filling
in the scripts Inter lacks. Code and values are Fira Code. The editor's icons
are [Tabler Icons](https://tabler.io/icons) (MIT, no credit asked), about
5,200 of them in outline and 1,050 filled; every icon is named in
`khy/EditorIcons.h` and `khy/EditorIconsNerd.h`:

| Namespace | Set | Look up names at |
|---|---|---|
| `ui::icons::tb` | Tabler Icons, outline: the editor's icons, in every UI font (titles, tabs, headings) | tabler.io/icons |
| `ui::icons::tbf` | Tabler Icons, filled: the same shape solid, for a state that is on | tabler.io/icons, Filled |
| `ui::icons::md` | Material Icons | fonts.google.com/icons |
| `ui::icons::nf` | Nerd Fonts symbols: file types (Seti), devicons, octicons, OS logos, powerline, weather | nerdfonts.com/cheat-sheet |

A name like `player-play` or `wb_sunny` becomes `PlayerPlay` or `WbSunny`. For
example, `ui::icons::tb::Camera` or `ui::icons::tbf::PlayerRecord`.

Pick the icon that says the state, not only the thing: Tabler has a shape for
each step (`PlayerPlay`, `PlayerPause`, `PlayerStop`, `PlayerRecord`;
`Loader2` while it runs, `CircleCheck` done, `CircleX` failed,
`AlertTriangle` a warning, `InfoCircle` a note; `Lock` and `LockOpen`;
`Eye` and `EyeOff`; `Wifi` and `WifiOff`). Outline is the normal look; the
filled twin (`tbf::`) shows "this one is on" (pinned, recording, the active
choice), so the change reads without its colour too.

Every editor control takes an icon and a tooltip. In debug builds, a
control with no tooltip asserts.

```cpp
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"

namespace gui = khy::gui;
namespace ui = khy::ui;
using namespace khy::ui::icons;

if (ui::button(tb::DeviceFloppy, "Save", "Write the scene to its file.")) save();
ui::toggle(tb::Eye, "##shown", &shown, "Show or hide it.");
if (ui::treeNode(tb::Bulb, "Lights", true, "Every light in the scene.")) { /* rows */ gui::treePop(); }
gui::checkbox("Paused", &paused);
ui::tip("Stop the simulation; the game keeps drawing."); // after any plain gui control
```

Panels call `khy::gui` (`khy/Gui.h`), never ImGui itself: the library is a
backend in `engine/src/backends/imgui/` (docs/BACKENDS.md, "Write a tool UI
backend"), and `tools/ci/check_layer.py` fails on an ImGui include anywhere
else. The names are ImGui's with a small first letter and no `Get`
(`ImGui::GetContentRegionAvail` is `gui::contentRegionAvail`), so ImGui's
own documentation still explains every call.

A picture in a panel (an atlas, a preview) is an engine texture turned into
a `gui::TextureId` with `gui::texture(texture)` (a `khy::Texture` or the
`rhi::Texture` a module made; the same id every time, 0 while the tool UI
isn't running). Draw it as a widget with `gui::image(id, size, uvMin, uvMax,
tint)` or anywhere with `DrawList::addImage`; the UVs pick a part of it, such
as an atlas cell. Call `gui::forgetTexture(texture)` before the texture is
destroyed (the id is freed a few frames later, after the frames still drawing
it). It works on Vulkan and on the GL tier. For a picture that is only a
file on disk, `gui::imageFile(path)` loads it once and gives its id.

```cpp
const gui::TextureId atlas = gui::texture(*m_atlas); // khy::Texture
gui::image(atlas, glm::vec2(32.0f), glm::vec2(uv.x, uv.y), glm::vec2(uv.z, uv.w)); // one cell
```

Three helpers stand in for plain calls (Dear ImGui 1.92 and 1.93 changed
what those calls mean):

| Use | Not | Why |
|---|---|---|
| `ui::pushFont(ui::Font::Code)` ... `gui::popFont()` | `gui::pushFont(font, size)` | Since 1.92 a font has no size of its own and `pushFont` asks for one. The helper pushes the font at the size the editor loaded it for. |
| `ui::line(dl, a, b, colour, thickness)` | `dl.addLine(a, b, ...)` | Since 1.93 a line drawn with whole numbers falls between pixels (a blurred, two-pixel line). The helper keeps "whole numbers name a pixel", the same rule rectangles follow. |
| `gui::sameLine(ui::contentRight() - width)` | ImGui's old `GetContentRegionMax()` | Removed from ImGui (obsolete since 1.90.9). |

The backend builds with `IMGUI_DISABLE_OBSOLETE_FUNCTIONS`, so a call ImGui
has renamed or replaced is a compile error in `GuiImGui.cpp` that names its
replacement, never a quiet redirect, and `GuiFlagChecks.inc` checks every
flag number against ImGui's.

The fonts are copied next to every game at build time. After updating a
font, run `tools/editor/gen_icons.py assets/fonts engine/include/khy` and
compare the old and new `EditorIcons.h`: a name that is gone is a compile
error where it is used, but check that sizes still match too (`kTabler` in
`src/backends/imgui/EditorUi.cpp` sets the icons' size next to text). Tabler's
codes run past U+FFFF, so ImGui is built with `IMGUI_USE_WCHAR32`. The
licences are in `docs/DEPENDENCIES.md`: MIT for Tabler Icons, SIL OFL 1.1 for
the text fonts, Apache 2.0 for Material Icons.


## Sounds, videos, tables and live data files (task 222 coverage)
- **A file's facts in the Inspector** (E4, E5, E8 of Kees's b68 review; like Unity's and Godot's import inspectors): pick a
  file in Project and the Inspector shows a table under its preview, read from the file's header (`khy/MediaInfo.h`; a model
  is read on a worker, "Reading the model..." meanwhile):
  - a **sound**: codec, sample rate, channels, bits, bit rate, length, file type, and its **player** right there (Play or
    Pause, Stop, Loop, a time bar to click or drag, Speed with a 1x button). No window of its own: the sound plays while you
    look at its facts.
  - a **picture** or texture: format, size, how a pixel is stored, bit depth, alpha, mip levels (in the file for KTX2 and
    DDS; the engine makes the rest for the others).
  - a **model** or animation file: meshes, vertices, triangles, materials, bones, animations (and the longest one's length),
    blend shapes, size in metres.
  - a **.mtl**: each material on the Material Editor's preview ball, with its colour, roughness (from Pr, or from Ns for older
    files), metallic, glow, opacity and its maps; a drop-down picks the material when the file has several.
- **Panel edges**: every gap between two docked panels has a grip of three dots in its middle, bright while the mouse is on
  it (E6); drag the gap to resize.
- **Files list, double-click**: a sound (.wav, .ogg, .opus, .mp3, .flac) plays at once and the Assets view is filtered to it; a video opens the **Video** window (its picture, Play/Pause, Stop, Loop, a time bar to drag, its
  sound; an AV1 .webm plays, any other video says why not and points at Encode to AV1 in the Inspector; right-click > Play and the
  Inspector's Play open it too); a model or image opens the Assets view; a .csv or .tsv opens the **Table** window (cells editable, Row and Column
  add, Save writes the file back with the same separator; khy/Csv.h); everything else opens as text in the Code tab.
- **Live reload of data files** (developer builds): `editor_placed.json` (the scene: placed models, lights, wires) and `things.json` are
  polled twice a second. A changed scene file re-runs the scripts so they put their models down with the new edits; a changed
  `things.json` replaces the things the file and the editor made (things scripts made stay). A file that does not parse is
  reported in the log and changes nothing. The editor's own saves are remembered, so Save does not reload.
- Python and CMake files are coloured in the Code tab; Tiled maps (.tmj, .tsj, .tmx, .tsx) open as JSON or markup.
