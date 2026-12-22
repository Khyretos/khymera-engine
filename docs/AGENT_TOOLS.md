# Driving the engine: commands, MCP and the live link

Everything you can do with Khymera from a keyboard, a script or an AI agent goes
through **one list of commands**. A person types `./khy run climb_race`; a
script adds `--json` and reads one JSON object; Claude, a local model or any
other MCP client calls the same command as an MCP tool named `run`. All three
are the same code (`tools/agent/khy_agent.py`, the `OPS` list), so they never
disagree, and this page is written from that list.

Think of it like Godot's single program: the engine folder is the one place,
`./khy` is the one door. You never need to know which script or folder does
what; ask `./khy` and it tells you, or read this page.

> Ask the manual first. Every command here has `--help`, and
> `./khy docs WORDS` searches the whole manual (every page, every project's
> README and notes) and answers with file and line. Agents are told the same.

## Quick start (people)

```bash
cd /media/development/Software/khymera-engine      # the engine folder (or the play folder)
./khy projects                  # every demo and game: built or not
./khy project climb_race        # one: what it is, its notes, its files by kind
./khy editor                    # the editor's Projects page: double-click one to open it
./khy editor climb_race         # or open that one straight away
./khy run climb_race            # run it 5 s on a virtual screen: errors, warnings, script prints
./khy shot climb_race           # a picture of frame 120 (build/agent/climb_race/game-120.png)
./khy shot climb_race --editor  # the same, with the editor around it
./khy record climb_race --seconds 10  # a 10 s AV1 film with sound (build/agent/climb_race/record.webm)
./khy refs climb_race           # the models, animations, textures and sounds it really loads
./khy refs climb_race --link    # and links to each in games/climb_race/references/ (see them in the editor)
./khy docs "make a minecraft"   # where the manual explains it
```

Making a game: `./khy new my_game`, `./khy build my_game`, `./khy run my_game`,
then edit `games/my_game/scripts/*.lua` and run again. The tutorial is
[tutorials/getting-started.md](tutorials/getting-started.md).

## Quick start (AI agents)

**Claude Code** in the engine folder picks the server up by itself: the
repository's `.mcp.json` starts `python3 tools/agent/khy_mcp.py`. Approve the
`khy` server once and the tools are there.

**Any other MCP client** (Claude Desktop, a local model behind an MCP-capable
chat app, Cursor, Zed...): add a stdio server whose command is

```bash
python3 /media/development/Software/khymera-engine/tools/agent/khy_mcp.py
```

(on Windows `python C:\path\to\khymera-engine\tools\agent\khy_mcp.py`). It
needs Python 3 and nothing else.

**An agent without MCP** (any model that can run shell commands): use
`./khy <command> ... --json`. The JSON is exactly what the MCP tool returns.

What the server tells every agent when it connects (its `instructions`):
read the manual before asking (`docs`, `read`); start with `projects` and
`project NAME`; edit Lua or JSON, then `run` and `shot` to check; `build`
after C++ changes; `check` and `test` before saying it is done; `lessons`
before tuning how something looks, moves or sounds; zero warnings.

A typical agent session:

1. `docs "voxel world"` → `docs/VOXELS.md` line 1, `demos/voxel_demo/README.md`.
2. `project voxel_demo` → its notes and its files by kind.
3. `read demos/voxel_demo/scripts/...lua`, `write` the change.
4. `run voxel_demo` → `{"ok": true, "errors": [], "warnings": [], "printed": [...]}`.
5. `shot voxel_demo` → the picture, which the model sees.
6. `check` → every repository check passes.

## Commands

Every command takes `--json`. The exit code is 0 when it worked, 1 when it ran
but found problems (a failed build, a run with errors), 2 when it could not
run (the message says why and what to do).

<!-- AGENT-TOOLS-START -->
| Command | What it does | Arguments |
|---|---|---|
| `./khy projects` | Every demo and game as a project: name, title, whether it is built. | `--kind`: only demos or only games |
| `./khy project` | One project: its manifest, its docs (README, DESIGN, TASKS) and every file it holds, by kind. | `name`: the project's folder name, e.g. climb_race or cloth_demo |
| `./khy new` | Make a new game from games/template (lower-case name, e.g. my_game). Build it next: ./khy build NAME. | `name`: the new game's name: lower-case letters, digits and _ |
| `./khy bake` | Bake a project's levels of detail and missing impostor cards ahead, so the game never builds them mid-frame (task 125). | `name`: the project whose models to bake<br>`--all`: bake every card again, not only the missing ones<br>`--timeout`: give up after this many seconds |
| `./khy build` | Build one project (its executable) or everything. Problems come back with file and line. | [`name`]: a project, khy_tests, khy_editor, or nothing for everything<br>`--jobs`: how many compile jobs at once<br>`--timeout`: give up after this many seconds |
| `./khy verify` | Check a project's animated body with the motion verifier (khy/MotionVerifier.h): every frame, joints past a person's range, arms or the held thing in the body, a hand off its grip, balance lost, both feet up without a jump, twitches; each problem with the frame, the body part, the amount and the setting to tune. "scenarios" runs the engine's own (kerb, run start, carry, stairs) headless. | `name`: the project whose player body to check, or 'scenarios' for the engine's own (kerb, run start, carry, stairs)<br>`--frames`: frames to run at 1/60 s each (default 600 = 10 s)<br>`--keys`: X key names to press after 3 s, e.g. 'w shift' to walk and run<br>`--pad`: a virtual gamepad that moves its sticks<br>`--env`: an engine switch, KHY_NAME=value (repeat for more)<br>`--window`: in a real window instead of a virtual screen |
| `./khy run` | Run a project for a number of frames (fixed 1/60 s each) on a virtual screen; returns its errors, warnings, what scripts printed, and the log. The run is drawn in software, so its speed says nothing about the game. | `name`: the project to run<br>`--frames`: frames to run at 1/60 s each (default 300 = 5 s of game time)<br>`--shots`: pictures at frames: 60,240 or 60:out/a.png,240:out/b.png<br>`--editor`: with the editor open around the game<br>`--scripts`: run this scripts folder instead of the project's own<br>`--keys`: X key names to press after 3 s, e.g. 'w space'<br>`--pad`: a virtual gamepad that moves its sticks<br>`--env`: an engine switch, KHY_NAME=value (repeat for more)<br>`--window`: in a real window on this desktop instead of a virtual screen |
| `./khy shot` | Take a picture of a project at a frame (the game, or with --editor the editor around it). Returns the PNG's path. | `name`: the project<br>`--frame`: the frame to take it at (default 120)<br>`--editor`: the editor around the game<br>`--out`: where to save the PNG (default build/agent/<project>/)<br>`--env`: an engine switch, KHY_NAME=value (repeat for more)<br>`--window`: in a real window (real GPU) instead of a virtual screen |
| `./khy record` | Record a project to an AV1 WebM film with its sound (a trailer, a cutscene, proof of a change): KHY_VIDEO_RECORD in the engine (Application::startVideoRecording). Game time runs at a fixed 1/60 s a frame, so the film plays at the real speed however slowly the computer draws. Returns the film's path, size and length. | `name`: the project to film<br>`--seconds`: how long, in game time (default 10)<br>`--fps`: pictures a second (default 30; 60 at most for the 1/60 s game clock)<br>`--quality`: 0 to 63, lower is better and bigger (default 30)<br>`--keys`: X key names to press after 3 s, e.g. 'w shift'<br>`--editor`: film the editor around the game<br>`--out`: where to save the .webm (default build/agent/<project>/record.webm)<br>`--env`: an engine switch, KHY_NAME=value (repeat for more)<br>`--window`: in a real window (real GPU) instead of a virtual screen |
| `./khy log` | The last run's log (./khy run or shot): every line, or only warnings and errors. | `name`: the project<br>`--problems`: only warnings and errors<br>`--grep`: only lines matching this regular expression<br>`--lines`: at most this many (the last ones) |
| `./khy refs` | The art and sound a project really loads (models, animations, textures, sounds), found by running it with KHY_ASSET_TRACE. | `name`: the project<br>`--frames`: how long to run it to see what it loads<br>`--fresh`: run again instead of using the last list<br>`--link`: also put a link to each file in <project>/references/<kind>/ (not committed) |
| `./khy test` | Run the engine's unit tests (all, or those matching a filter such as 'Climb*'). Returns the failures. | [`filter`]: a gtest filter, e.g. 'Climb*' or 'Mood.*:Ui.*'<br>`--timeout`: give up after this many seconds |
| `./khy check` | Run the repository checks, which are the scripts tools/ci/check_<name>.py (layer, credits, licences, lessons, includes...), all or one by name (check layer, check credits); with a project name, run that project and fail on any warning. A check is not a project: do not use run for it. | [`what`]: all (default), one of: layer, includes, lua-formats, sdl-events, fixed-input, game-modules, demo-coverage, dependencies, sounds, lessons, input-smoke, manual, agent, bake-complete, capture-log, cc0-build, const-calls, cpp-standard, credits, determinism, film-speed, float-to-string, generated, isolation-io, licences, logo-colours, lua-and-multi, lua-engine-rawget, no-addresses, no-avx, no-dev-tools, overlay-encoding, panel-style, patch-new-files, pins, proof-similarity, readme-programs, sound-events, std-includes, test-temp, vma-usage, yard-parking, a FILE or folder (Lua, JSON, YAML, game.json, .jsonl, SQLite: the built-in checker), or a project name to run it and fail on warnings |
| `./khy files` | The files of a project (or of any folder in the repository), by kind; a pattern such as '*.lua' narrows them. | `name`: a project, or a folder of the repository such as docs or engine/include/khy<br>`--pattern`: only files matching this, e.g. '*.lua' |
| `./khy read` | Read a text file of the repository (a line range with --start/--count). | `path`: a file, relative to the engine folder<br>`--start`: first line (1 = the top)<br>`--count`: how many lines |
| `./khy find` | Search the text files of the repository for a piece of text: file:line and the line itself for each match, so you can jump to it with read --start. A folder or file narrows it. Use this instead of paging through a big file. | `text`: the text to look for (case does not matter), e.g. KHY_ENABLE_JOLT<br>[`path`]: a file or folder to look in (default: the whole repository)<br>`--regex`: the text is a regular expression<br>`--case`: match upper and lower case exactly<br>`--limit`: at most this many matches shown |
| `./khy symbols` | List what a source file defines: functions, types, macros, with line numbers (the top level only), optionally only those whose line holds a word. Use it to see which names a header has before you look for them one by one. | `path`: a source file, relative to the engine folder<br>[`text`]: only definitions whose line holds this word (case does not matter)<br>`--limit`: at most this many shown |
| `./khy write` | Write a text file in the repository: the WHOLE file, replacing what was there. A long file that would shrink a lot is refused unless replace is set; change part of a file with edit, insert, append or replace_lines instead. | `path`: a file, relative to the engine folder<br>`text`: the whole new text ('-' reads it from stdin)<br>`--replace`: yes, replace a long file by a much shorter text (otherwise refused: use edit) |
| `./khy edit` | Change a part of a text file: the exact old text becomes the new text. The old text must be in the file exactly once (say more of the surroundings to make it unique). Use find or read first to see the text. | `path`: a file, relative to the engine folder<br>`old`: the exact text to replace; it must be in the file exactly once<br>`new`: what it becomes |
| `./khy insert` | Put text into a text file before the given line (line 1 = at the top; the number of lines + 1 = at the end). | `path`: a file, relative to the engine folder<br>`line`: insert before this line (1 = top; lines + 1 = the end)<br>`text`: the lines to insert |
| `./khy append` | Add text at the end of a text file. | `path`: a file, relative to the engine folder<br>`text`: the lines to add at the end |
| `./khy replace_lines` | Replace the lines start to end (both included) of a text file with new text (empty text removes them). Read them first. | `path`: a file, relative to the engine folder<br>`start`: first line to replace<br>`end`: last line to replace (included)<br>`text`: the new lines (empty removes the lines) |
| `./khy get` | Read a value from a JSON file (game.json, a .scene.json, any data file) by key: title, modules[0], requirements.minimum.vram_mb. No key: the top-level keys. | `file`: a JSON file, e.g. games/climb_race/game.json<br>[`key`]: title, modules[0], requirements.minimum.vram_mb ... |
| `./khy set` | Set a value in a JSON file by key; the value is read as JSON when it parses (3, true, [1,2], {"a":1}), else as text. --delete removes the key. | `file`: a JSON file<br>`key`: the key, as for get<br>[`value`]: the new value: JSON (3, true, [1,2]) or text<br>`--delete`: remove the key instead |
| `./khy import_asset` | Copy one model (with its textures) or animation from the shared asset folders (assets/synty and the others) into a project's own assets/, so the game can load it: a game only loads, and an export only ships, what is in its folder. | `names`: model or animation names, pack-qualified, space separated: 'POLYGON_NatureBiomes_AlpineMountain/SM_Env_Pine_01 ...'<br>[`project`]: the project's name or folder (default: the open one) |
| `./khy assets` | The shared asset folders (assets/): packs, animations, models, sounds; a pattern ('*Knight*', '*.glb') finds files. | [`pattern`]: find files: '*Knight*', '*.glb', 'assets/animations/*'<br>`--limit`: at most this many |
| `./khy docs` | Search the manual (docs/, every project's README and design notes) for words; returns the best places with file:line. Read one with ./khy read. | `words`: what to look for, e.g. 'voxel minecraft' or 'how to add a sound'<br>`--limit`: at most this many places<br>`--lessons`: search the lessons too (./khy lessons is better for them) |
| `./khy design` | A project's own design documents: its notes (README, IDEA, TASKS...) and every page in its docs/ folder, with the pictures they show. Without --words: each page's title and sections. With --words: the places that say them. | `name`: the project's folder name, e.g. kreative_destruction<br>`--words`: what to look for in its design documents; leave out to list them<br>`--limit`: at most this many places |
| `./khy lessons` | Lessons learned (docs/lessons): the fixes already made and the settings that worked. Look before tuning how something looks, moves or sounds. | `words`: what to look for, e.g. 'ledge grab hands'<br>`--limit`: at most this many |
| `./khy analyze` | The Project Analyzer: is this project in good shape? Asset ids (copies, orphans), data files that do not parse, level leaks, scripts naming files that are not in the project, assets nothing uses. Read-only unless --fix, which gives assets and the project their ids. The name may also be any folder. | `name`: the project, or any folder<br>`--fix`: give assets and the project their ids (otherwise nothing is written but the report in .khy/)<br>`--no-unused`: leave out the list of assets nothing uses |
| `./khy ids` | Every asset of a project with its UUID (the .meta file beside it), or one by its id: ids <project> [kind], ids <project> --find <id>. | `name`: the project, or any folder<br>[`kind`]: only this kind: model, image, sound, font, script, ui, scene, level, prefab, data<br>`--find`: the asset with this UUID<br>`--fix`: make the missing ids first |
| `./khy history` | What happened in a project (.khy/history.jsonl), and time travel: --versions FILE lists a text file's kept versions, --restore-file FILE --at TIME puts one back, --lost FILE lists things (a placed model, a light) the file had and has no more, --restore-part FILE --pointer /added/NAME brings one back, --point [LABEL] keeps every text file now, --points lists them, --diff POINT shows what restoring would change, --restore POINT puts the changed and missing files back. Git stays the real backup. | `name`: the project, or any folder<br>`--last`: how many events (default 40)<br>`--versions`: kept versions of this file, relative to the project<br>`--restore-file`: put this file back (needs --at)<br>`--at`: the time of the version, as --versions prints it<br>`--lost`: things this JSON file had in a kept version and has no more<br>`--restore-part`: bring one lost thing back into this file (needs --pointer)<br>`--pointer`: the thing, as --lost prints it, e.g. /added/Crate_3<br>`--point`: keep every text file now, with an optional label<br>`--points`: list the kept points<br>`--diff`: what restoring this point would change<br>`--restore`: put this point's changed and missing files back (each is kept first) |
| `./khy open` | Open a project in the editor in a window on this computer (it keeps running; this returns at once). | `name`: the project to open in the editor<br>`--page`: start on this editor page (projects: the project list) |
| `./khy live` | Talk to a running game or editor (started with ./khy open or KHY_LIVE=1): run Lua, run an editor command or go to a view, list and pick things in the scene, take a picture, read the problems. | `what`: what to ask the running program<br>[`arg`]: lua: the code; console: a developer-console line (god, timescale 0.5, a game's own command; empty lists them and the flags); command: an editor command or step, e.g. workspace.assets, asset.forward=+y, asset.addGrip, scene.click=0.5:0.5 (./khy live command list shows all); objects: words to filter the scene's things by; select: the name of a thing in the scene (words of it are enough); point: a control's name|what to do there; shot: the PNG path; open: a project name; log: how many lines<br>`--port`: the live port (default 7357, or KHY_LIVE_PORT) |
| `./khy goto` | Open a file in the editor's Code tab and put the view on a line (the person sees it). FILE is relative to the project or absolute. | `file`: the file, relative to the project or absolute<br>`line`: 1-based line<br>`--col`: 1-based column<br>`--port`: the live port (default 7357, or KHY_LIVE_PORT) |
| `./khy manual` | Open a page of the manual in the editor's Manual tab so the person reads it there. PAGE is docs/NAME.md (an anchor after # is ignored). | `page`: the page, docs/EDITOR.md<br>`--port`: the live port (default 7357, or KHY_LIVE_PORT) |
| `./khy highlight` | Highlight a range of lines in the editor's Code tab, with an optional note beside it. It stays until `highlight --clear` unless --seconds is given. | [`file`]: the file<br>`--line`: first line<br>`--end-line`: last line (default: the first)<br>`--col`: start column<br>`--end-col`: end column (default: end of the last line)<br>`--note`: a short remark shown beside it<br>`--seconds`: fade after this long (default: stays)<br>`--clear`: remove the highlights (of FILE, or all)<br>`--port`: the live port (default 7357, or KHY_LIVE_PORT) |
| `./khy pulse` | Make one control in the open editor flash for 1-3 seconds so the person sees where to look; they can still click it. CONTROL is its name or the id `live ui_items` gives. | `control`: the control's name as the editor shows it, or its ui_items id<br>`--seconds`: 1 to 3 (default 2)<br>`--note`: a short line shown next to it<br>`--port`: the live port (default 7357, or KHY_LIVE_PORT) |
| `./khy suggest` | Propose an edit to a file as a diff the person accepts or rejects in the editor: lines LINE..END_LINE become TEXT (END_LINE = LINE-1 inserts before LINE). Nothing changes until `accept ID`. | `file`: the file<br>`line`: first line to replace<br>`text`: the new lines (\n for a newline); empty deletes the lines<br>`--end-line`: last line to replace (default: LINE; LINE-1 inserts before LINE)<br>`--title`: what the edit does, shown on the diff<br>`--port`: the live port (default 7357, or KHY_LIVE_PORT) |
| `./khy suggestions` | List the edits proposed with `suggest` (pending ones, or all with --all) and their diffs. | `--all`: include accepted and rejected ones<br>`--port`: the live port (default 7357, or KHY_LIVE_PORT) |
| `./khy accept` | Apply a suggested edit (the same as the person's Accept click). An open file is changed but left unsaved; a closed one is written. | `id`: the suggestion's id from `suggest`<br>`--port`: the live port (default 7357, or KHY_LIVE_PORT) |
| `./khy reject` | Drop a suggested edit without changing the file. | `id`: the suggestion's id<br>`--port`: the live port (default 7357, or KHY_LIVE_PORT) |
| `./khy add` | Add a thing to the open editor's scene, as + Add does: at the middle of the view, picked, and Ctrl+Z takes it away. | `kind`: what to add to the scene<br>`--port`: the live port (default 7357, or KHY_LIVE_PORT) |
| `./khy component` | Give the picked thing a component, as + Add component does (its prefab gets it); Ctrl+Z takes it off again. | `name`: the component to put on the picked thing<br>`--port`: the live port (default 7357, or KHY_LIVE_PORT) |
| `./khy export` | Make the release of a game with all its assets (a folder and an archive per platform), from the programs already built. | `name`: the project to release<br>`--platform`: linux, windows or android, comma separated (default linux)<br>`--out`: where the release folders go (default dist/export)<br>`--timeout`: give up after this many seconds |
| `./khy play` | Play the game in the open editor as a player does: press and hold keys, click and move the mouse in the game, then take a picture and give the keys back to the editor. | `--step`: one step: a key (Return, E, Space, w:1.5 held 1.5 s), click:X,Y (pixels of a live shot), look:DX,DY or wait:SECONDS<br>`--stay`: leave the keys with the game afterwards<br>`--port`: the live port (default 7357, or KHY_LIVE_PORT) |
| `./khy point` | Show the person a control in the open editor: a glowing frame, an arrow and a note on it, until they click it. | `control`: the button, field or menu's name as the editor shows it (Play, Save, Filter nodes), a panel's tab (Inspector), all of a panel (Inspector panel) or a Scene tree row (the thing's name)<br>`--note`: a short line on what to do there, shown next to it<br>`--port`: the live port (default 7357, or KHY_LIVE_PORT) |
<!-- AGENT-TOOLS-END -->

### What the results look like

- `run`, `shot`, `refs`: `ok`, `errors` and `warnings` (each "Module: message",
  the file:line first when there is one), `printed` (what the scripts printed),
  `screenshots`, `log` (the whole log, kept in `build/agent/<project>/last.log`
  for `./khy log`). `shot` adds `picture`, the PNG's path; over MCP the picture
  itself comes back too, so the model looks at it.
- `build`: `ok`, `errors` and `warnings` as `{level, file, line, text}`,
  `seconds`, the last lines of output when it failed.
- `test`: `passed`, `skipped`, `failed` (test names).
- `check`: one row per check (`layer`, `includes`, `lua-formats`, `sdl-events`, `fixed-input`,
  `game-modules`, `demo-coverage`, `dependencies`, `sounds`, `lessons`,
  `input-smoke`, `manual`, `agent`), the same ones CI runs.
- `get`/`set`: the value (and the old one). Keys are dotted:
  `requirements.minimum.vram_mb`, `modules[0]`; `modules[N]` with N the
  length adds an item.

### Where runs happen

`run` and `shot` run the project's own program for a fixed number of frames at
1/60 s each (`KHY_FIXED_DT`, `KHY_QUIT_AT_FRAME`), on a virtual screen (Xvfb
with software Vulkan) unless `--window` is given, so they work on a server and
never take over your desktop. They go through `tools/check_game`, which CI uses
too. `--env KHY_NAME=value` passes any engine switch
([WHERE_IS_WHAT.md](WHERE_IS_WHAT.md) lists them). Pictures from a virtual
screen are for checking; looks are judged on the real GPU (`--window`).

## The editor's Projects page

`./khy editor` (and the desktop icon, `./khy install-icon`) opens the editor
on its **Projects** page: every demo and game, demos first, with a search box.
Pick one to see its title, description and tags, what it is made of (how many
scripts, code files, models, animations, textures, sounds, notes) and its notes
(README, DESIGN, TASKS), which open in the Code tab. **Double-click** it, or
press **Open in editor**, and its own program starts with the editor open
around it; the Files view then shows that project's folder. The page is also a
tab (Projects) and a command (File: Projects, **Ctrl+Shift+O**) in every
project, so you can switch from one to another.

A project that is not built yet is greyed, with the command that builds it.
The list is the same one `./khy projects` prints (engine/src/ProjectList.cpp
and `tools/agent/khy_agent.py` follow the same rules: a folder in `demos/` or
`games/` with a `game.json` or a `CMakeLists.txt`; its program is the
`khy_add_game()` target). A project written only in Lua names the program it
runs in with `"host"` in its `game.json` (`two_d_demo` runs in `starter_game`,
`first_lua_game` in `khy_demo`) and opens there with its own `scripts/`; a
project tagged `library` with no program (`command_kit`) is built into others
and has nothing to open.

## The live link

A project opened from the Projects page or with `./khy open NAME` listens on
this computer for requests, so an agent (or you, from a terminal) can work in
the running game the way a person at the keyboard does:

```bash
./khy live ping                         # which programs are open, on which port: each answer names its
                                        # project (project_name, project_id, project_folder) and says
                                        # "launcher": true for the start screen, which has the same title
./khy live lua "print(#world.bodies())" # run Lua in the game; what it printed comes back
./khy live console "god"                # a developer-console line (~ in the game); what it printed comes back
./khy live console                      # the console's commands (the game's own too) and its flags
./khy live command list                 # every editor command (the palette's list)
./khy live command view.problems        # run one
./khy live select "door shop"            # pick a thing in the scene (see below)
./khy live shot look.png                # a picture of the next frame (real GPU when it has one)
./khy live problems                     # the Problems panel: every distinct warning and error
./khy live log 50                       # the last 50 log messages
./khy live open climb_race              # open another project, as a double-click on the Projects page does
./khy live quit                         # close it
```

Over MCP it is the `live` tool (`what`, `arg`, `port`); `shot` returns the
picture to the model.

**Tabs:** ImGui lays a docked tab bar out one frame late, so a tab that just appeared or moved has the wrong
rectangle for a frame. `ui_items` says `"tabsSettled": false` then; ask again (the Python driver does, up to 8 times).

**Drop-down lists:** a combo is an item of `"kind": "combo"` with `"value"` (what it shows now) and `"options"` (its
choices, when the editor gives them as a list; empty when it fills the list as it opens). Click its rectangle, then the
choice: while open, each choice is an item of its own in a `##Combo_..` popup.

**While the program is starting or busy.** The link listens as soon as the program starts, before the window's GPU
and the modules are made, and a small thread of its own answers `ping` when the main thread is not looking (not yet, or for
more than half a second):

```json
{"ok":true,"early":true,"ready":false,"program":"starting","stage":"Editor","frame":0,"stalled":3.4,"port":7357}
```

`stage` is the module starting (or whose `frameStart` is running), `frame` the frames so far, `stalled` the seconds since
the main loop last answered. A test waits for `"ready"` to be missing or `true` (the normal answer has no `early`), and when it
times out it can say where the program was. Every other request waits for the main thread, as before. [theory]

**What the editor last said.** Every editor answer carries `status` (the menu bar's line), `toast` (the red "new errors"
note), each `{"text", "serial", "showing"}` (`serial` goes up with every new note, so a repeated text is still seen), and
`notes`, the last dozen of both, oldest first. [theory]

**First question:** with `KHY_LIVE=<port>` the control list runs from the first frame. Without it, the first `ui_items`
starts the list and says `"fresh": "..."`: ask again a frame later for the whole page. Controls that draw their own
words (the launcher's project cards, the Code view's text) carry them in `shown`, and every tooltip comes whole
(title and explanation) in `tip`.

### Doing in the editor what Kees does by hand

The editor's views (the left icon bar: Scene, Code, Graph, Procedural,
Animation, Assets, UI), picking a thing and the Assets view's axes and grips
are all reachable from outside. Every answer says which view is showing and
what is picked (`"view"`, `"selected"`), so the agent always knows where it is:

```bash
./khy live command editor.open             # the editor over the game
./khy live command workspace.assets        # go to a view: workspace.scene, .code, .graph, .procedural, .animation, .assets, .ui
./khy live objects model                   # the scene tree's rows (name, kind): a kind (model, light, body...) or words of a name
./khy live select "SM_Wep_Sword"           # pick a thing, as a click on its scene tree row (words of the name are enough; "a|b" = first found)
./khy live select @character               # a character no controller carries (@player: the player); row ids change with the packs
./khy live command scene.frame             # frame it (F)
./khy live command asset.forward=+y        # its forward axis (+x -x +y -y +z -z), saved in the game's interactions.json
./khy live command asset.up=+z             # its up axis
./khy live command asset.addGrip           # a grip where a hand holds it
./khy live command scene.click=0.5:0.5     # a click in the scene view (share of width:height) picks what is there
./khy live command scene.lock              # the Scene tree's padlock on the picked thing (scene.unlock opens it)
./khy live command scene.hide              # the Scene tree's eye on the picked model, light, effect or sound (scene.show brings it back; a script's light keeps it in the level, an effect or sound lasts while it plays); Lua: editor.visible(inst[, on]), editor.lock(inst[, on]) [theory]
./khy live controls                        # the names of the buttons, fields and menu rows on screen now
./khy live key "J 300"                     # press J for the game, held 300 ms (hands the editor's Game input to the game first)
./khy live point "Play|Press this to try your game"   # show the person a control: glowing frame, arrow, note
./khy live shot look.png                   # see the result
```

`point` (also the agent tool `./khy point Play --note "..."`) is how an
assistant shows a beginner where to click. It finds the control by its
visible name (any case; part of the name is enough), or else by its
tooltip, and stays until the person clicks it, clicks the note or presses
Escape. Only what is on screen can be pointed at: a control in a closed panel
or menu answers `"ok": false` with `"on_screen"`, the names there now; open
the panel first (`./khy live command view.<panel>`). Steps for pictures:
`KHY_EDITOR_RUN="view.scene,select=crate,scene.lock,ui.point=Play|Try it"`.

`./khy live command list` gives every palette command and, under `"steps"`,
the ones that take a value (above, plus `code.type=TEXT`, `code.complete`,
`code.save` for the Code view). A step on a model with nothing picked fails
with "select a model first". Anything else the editor does has a palette
command or an `editor.*` Lua function (`./khy live lua "editor.undo()"`).

How it works: one JSON object per line each way over TCP on **127.0.0.1**
port 7357 (the next free one up to 7366 when several programs are open), read
once a frame on the main thread, so a request runs between two frames.
`{"what":"lua","arg":"print(1)"}` → `{"ok":true,"output":["1"],"problems":[]}`.
The code is `engine/src/modules/LiveLinkModule.cpp` (requests) and
`engine/src/live/LiveServer.cpp` (the socket, no library).

Safety: it listens on this computer only (never the network), only in
developer builds (shipping builds compile it out with the editor), and only
when asked (`KHY_LIVE=1`, which `./khy open`, `./khy editor` and the Projects
page set). `KHY_LIVE=<port>` picks another first port. A connection whose first
character is not `{` is closed without reading the rest: a web page can make
the browser send text to this port, but always with an HTTP line first. Other
programs on this computer can still use the link.

## AI tools: show the person where to look, and propose edits [theory]

Task 236. An assistant can steer the open editor without touching what the person is doing. Each is a command (`./khy NAME`),
an MCP tool of the same name and a live-link request; they only fill lists (`khy/AiTools.h`), the editor's panels draw them.

| Command | What it does | Live request |
|---|---|---|
| `khy goto FILE LINE [--col N]` | Opens the file in the Code tab with the view on that line | `open_at`, arg `FILE:LINE[:COL]` |
| `khy manual PAGE` | Opens that manual page (docs/NAME.md) in the editor's Manual tab; the chat's page buttons do the same | `open_manual`, arg `docs/EDITOR.md` |
| `khy highlight FILE --line A --end-line B --note "look"` | Marks the lines; stays until `--clear` or `--seconds` runs out | `highlight`, `clear_highlights` |
| `khy pulse CONTROL --seconds 2 --note "press"` | The control flashes for 1-3 s (clamped); the person can click it as usual. CONTROL is its name or a `ui_items` id | `pulse`, arg `NAME-or-ID|seconds|note` |
| `khy point CONTROL --note "..."` | The older pointer: frame, arrow and bubble until the person clicks it | `point` |
| `khy suggest FILE LINE TEXT --end-line B --title "..."` | A diff the person accepts or rejects: lines LINE..B become TEXT (B = LINE-1 inserts). The old lines are remembered, so an edit that went stale is refused | `suggest` |
| `khy suggestions [--all]`, `khy accept ID`, `khy reject ID` | List the diffs, apply one (what the Accept button does) or drop it | `suggestions`, `accept`, `reject` |

`accept` changes the open file's text and leaves it unsaved, so Ctrl+Z and Ctrl+S work as always; a file that is not open is written.

For the editor panels (the drawing is not done yet; these are the functions to call, all in `khy/AiTools.h` unless noted):

- every frame in the Code tab: `aitools::highlights(path)` (ranges with `note`), `aitools::suggestions()` and `aitools::diffRows(old, new)` for the Accept / Reject view; the click calls `aitools::applySuggestion(id, currentText, &result, &err)` then `EditorModule::setCodeText(path, result)` and `aitools::markSuggestion(id, State::Accepted)`; Reject calls `markSuggestion(id, State::Rejected)`.
- anywhere: `aitools::pulses()`; match a pulse to a control by `itemId` (the id `uiprobe::items()` reports) or `label`, and draw while `now() < until`.
- `EditorModule::showCodeAt(path, line, col)`, `codeText(path, &text)` and `setCodeText(path, text)` reach the Code tab.

## Safety and limits

- `read`, `write`, `get`, `set` and `files` only touch files inside the engine
  folder; `write` and `set` refuse `.git/` and the build folders. Changes show
  up in `git status` like any edit.
- Nothing is pushed, uploaded or installed by these commands.
- Big files: `read` asks for `--start`/`--count` above 400 kB and refuses
  binary files (models, pictures); `refs` and `project` list those instead.

## Adding a command

1. Write `op_<name>(a)` in `tools/agent/khy_agent.py`: a docstring (its first
   sentence is the help line and the MCP description), arguments read from
   `a`, a dict returned, `Fail("what went wrong and what to do")` on failure.
2. Add one line to `OPS` with its arguments (`help` is also the MCP
   description; `type=int` becomes an integer, `store_true` a boolean).
3. `python3 tools/agent/khy_agent.py help --write-docs` writes the table
   above again; `tools/agent/test_khy_agent.py` fails until the page matches.
4. Add it to the `case` in `tools/launcher/khy.sh` so `./khy <name>` finds it.
5. `python3 -W error -m unittest discover -s tools/agent -p 'test_*.py'`.

## Files

| Path | What |
|---|---|
| `tools/agent/khy_agent.py` | The commands (`OPS`), the command line, `--json` |
| `tools/agent/khy_mcp.py` | The MCP server (stdio, JSON-RPC 2.0, standard library only) |
| `tools/agent/khy_live.py` | The live link's client |
| `tools/agent/test_khy_agent.py` | Their tests (CI runs them) |
| `tools/agent/record_session.py` | Records a whole agent session over MCP (proof: every call, answer and picture in OUT/session.md) |
| `.mcp.json` | Claude Code's entry for the server |
| `tools/launcher/khy.sh` | `./khy`: the one door (bin/khy in a build) |
| `tools/check_game` | Runs a project headless; `--json` is what `run` reads |
| `engine/src/ProjectList.cpp` | The project list in C++ (the Projects page) |
| `engine/src/modules/EditorProjectsUi.cpp` | The Projects page |
| `engine/src/modules/LiveLinkModule.cpp`, `engine/src/live/LiveServer.cpp` | The live link |

## Proof tags in what you report

When you report a task as done, tag the claim: `[theory]` (written, nobody followed the steps and saw the result),
`[proven]` (reproduced by following the steps, with a link to the proof: picture, video or log) or `[refactor]` (was
proven, then it or something it depends on changed, so run the steps again; until then it is `[theory]`). A step that
fails or needs a hidden command is a failed test, not a wording problem.
See [lessons/feel/proof-tags.md](lessons/feel/proof-tags.md).
