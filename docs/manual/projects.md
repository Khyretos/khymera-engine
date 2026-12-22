# Projects: what a game folder is

A **project** is a folder you can open in the editor, in VS Code, or hand to an AI. Every demo (`demos/<name>/`)
and every game (`games/<name>/`) is a project. `python3 tools/project/khy_project.py list` lists them.

## What is in a project today

```
games/my_game/
  game.json          who it is: id, title, description, tags, the modules it uses, minimum hardware
  main.cpp           builds the Application and adds the modules (a dozen lines)
  CMakeLists.txt     one khy_add_game(...) line plus the files it copies next to the program
  scripts/           Lua: the game itself (game.lua reloads when you save)
  ui/                RML (layout) and RCSS (style) files for menus and HUDs
  models/ scenes/ moods/   the game's own assets, found by name like scripts
  *.cpp *.h          a module of your own, only when Lua is not enough
  README.md          what you see and which keys to press (the docs site shows it as a page)
```

Nothing else is needed. The smallest project is a `game.json` and one Lua file (see
[`games/first_lua_game`](make/first_lua_game.md), which runs inside the showcase with no C++ at all).

### `game.json`

| Field | Meaning |
|---|---|
| `id` | Required. Unique, e.g. `engine.khy.voxel_demo`. Two folders with the same id are the same game. |
| `title`, `description` | Required title; the description is shown in the project list. |
| `version`, `engine_version` | Plain version strings. |
| `tags` | Words for searching (`demo`, `racing`, `voxels`...). |
| `modules` | The engine modules it uses (`Settings`, `Input`, `RigidBodies`, `Models`, `UI`, `Audio`, `Scripts`, ...). Declared by you; the list on each [recipe page](make/index.md) is read from here. |
| `requirements` | Minimum and recommended VRAM and Vulkan version, and notes (`khy/HardwareCheck.h`). |
| `icon`, `banner` | Optional pictures, relative to the folder. |
| `host` | A project written only in Lua (no `CMakeLists.txt`): the program it runs in, e.g. `starter_game` or `khy_demo`. `./khy run`, `./khy open` and the editor's Projects page start that program with `KHY_SCRIPTS_DIR` set to the project's `scripts/`. A project with no program and no host, tagged `library` (`command_kit`), is built into other projects and is not opened. |

The reader is `khy::loadGameManifest` (`khy/GameManifest.h`); a bad manifest names the problem in plain words.

## The layout every project is moving to (task 223)

Kees wants each project to be simple enough that **any AI, or he, can read it**, and to hold its own references
(models, clips, scripts) so you can see how they work. The target layout:

```
my_game/
  game.json          the project file (same as today)
  TASKS.md           the game's task list: what is done, what is next
  IDEA.md            the game idea: what it is, who plays it, what makes it fun
  README.md          how to run it and what to look for
  src/               C++ (a module of your own)
  scripts/           Lua
  ui/                RML and RCSS
  animation/         everything about how the characters move (see below)
  assets/            the models, sounds and clips this game uses, copied or linked locally
  docs/              notes, evidence, screenshots and videos for this game
```

`animation/` is where you look to see how the procedural animation ties together for this game: which clips it plays,
which procedural layers it adds on top (`PlayerBody`, `PlayerGestures`, ...), and the numbers it tuned. The map of
the engine blocks is in [procedural animation](animation.md).

Status: the project files exist for all 40 demos and games. The folders above (`src/`, `assets/`, `docs/`,
`animation/`) are created by the big rewrite, task 223. Until it lands, code sits next to `main.cpp` and assets are
found by name from your asset packs (`KHY_ASSETS_DIR`, [assets](../ASSETS.md)). The manual's recipe pages read the real
folders, so they stay right through that move.

## Where assets come from

- **Local packs.** Synty, Unity Asset Store packs and Mixamo files stay on your disk and are never committed. Point
  `KHY_ASSETS_DIR` at them. The engine finds a model by name through `khy::AssetCatalog`.
- **Our own.** Fonts, branding, moods, scenes and UI files are in `assets/` in git; CC0 bodies and sounds are noted with their licence.
- **A game's own files** go in the project folder (`models/`, `scenes/`, `moods/`) and are found before the packs.
- `tools/assets` lists and checks packs (`khy_assets`). Known gap: it only looks in `assets/synty`, so it reports
  other packs as missing (tech debt TD-2).

## Opening a project

Only open projects from people you trust: a project contains code, and that code runs on your computer.

| In | How |
|---|---|
| the editor | `./khy editor` opens the showcase with the editor on top, and the Files view shows the open game's folder. A list of every project you double-click to open is the launcher, editor phase 5: not built yet |
| a terminal | `./khy game NAME` or `./khy demo NAME` in `build/bin` |
| VS Code | `python3 tools/project/khy_project.py sync NAME`, then open the folder: includes resolve, no red squiggles |
| a check | `tools/check_game NAME` |

## Make a new project

```sh
tools/new_game my_game        # copies games/template to games/my_game
cmake --build build
tools/check_game my_game      # prints OK or FAILED
```

Then follow [make this kind of game](make/index.md) for the kind you want.
