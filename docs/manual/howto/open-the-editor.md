# Open the editor and a project

The editor runs **inside the game**: you open a project by playing it, and the editor sits around the running game.
Everything you change, you see at once. This guide starts the editor, opens a project and shows what each part of
the window is for.

**You need:** a build of the engine (see [Install and build](../../BUILDING.md)), or the play folder from a release.

## 1. Start the editor

1. Open a terminal in the build's `bin` folder (`build/bin` after a build, or the play folder).
2. Type `./khy editor` and press ++enter++. On Windows, double-click `editor\khy_editor.exe` instead.
3. The editor opens on the **Projects** page.

```bash
cd build/bin
./khy editor                 # the Projects page
./khy editor climb_race      # or open one project straight away
```

> [!NOTE]
> `./khy editor` starts `editor/khy_editor`, which is the showcase game under a second name; a program started as
> `khy_editor` opens with the editor. In any developer build, **F2** shows or hides the editor over a running game,
> and `KHY_EDITOR=1` starts a game with it open. Shipping builds leave the editor out.

## 2. Pick a project

```figure
src: ../media/howto/projects.jpg
caption: The Projects page lists every demo and game. Pick one to see what it is made of.
alt: The editor's Projects page: a list of demos on the left, the picked project's details on the right.
1 @ 30,11.5: Type part of a name, a tag or an idea to find a project.
2 @ 42.4,11.5: **New game** makes a game of your own from the starter template ([Make a new game](new-game.md)).
3 @ 25,17.8: Click a project to see it; **double-click** to open it.
4 @ 48.4,28: **Open in editor** starts that project with the editor around it.
5 @ 47,54.5: Its notes (`IDEA.md`, `README.md`, `TASKS.md`) open in the Code tab.
```

1. Find the project in the list, or type in the search box above it (mark 1).
2. Click it once to read what it is and what it is made of: scripts, code, models, animations, textures, sounds.
3. **Double-click** it, or press **Open in editor** (mark 4). The game starts with the editor around it.

The Projects page is also a tab in every project: **File > Projects**, or ++ctrl+shift+o++.

## 3. Find your way around

```figure
src: ../media/howto/editor-welcome.jpg
caption: The editor's window. The middle shows the game itself, running; the Welcome tab lists the shortcuts.
alt: The editor with the Welcome tab open: menus at the top, side bar left, inspector right, panels at the bottom.
1 @ 6,3.2: **Menus**: File, Edit, View, Run and Help. Help > Manual (++shift+f1++) opens this manual.
2 @ 37.5,3.2: **Play**, pause and step. Play (++f5++) gives the game the whole window; ++f2++ brings the editor back.
3 @ 55,3.2: **Search Everything** (++ctrl+p++): commands, settings, files, functions and manual pages.
4 @ 2.6,17: The **activity bar** picks what the side bar shows: Scene, Code, Files, Search, Systems.
5 @ 12,37: The **side bar**: the scene tree, the game's files, search results.
6 @ 49,33: The **middle**: the running game, and tabs for Welcome, Settings, Code and the graphs.
7 @ 88,7: The **inspector**: the live values of what you picked. Drag a number or type a new one.
8 @ 32.5,70.3: The **bottom panel**: Problems, Output, the Lua console and the game's own panels.
9 @ 6,97: The **status bar**: errors and warnings, play state, the frame time against its budget.
```

| Press | To |
|---|---|
| ++f2++ | show or hide the editor |
| ++f5++ | play the game the way a player sees it (++f2++ comes back) |
| ++ctrl+p++ or ++shift++ twice | Search Everything |
| ++ctrl+shift+p++ | the command palette (commands only) |
| ++ctrl+s++ | save |
| ++ctrl+z++ / ++ctrl+y++ | undo / redo |
| ++q++ ++w++ ++e++ ++r++ | select, move, rotate, scale (mouse over the scene) |
| right mouse + ++w++ ++a++ ++s++ ++d++ | fly the free camera |
| ++ctrl+g++ | game input: the game gets the mouse and keys |
| ++shift+f1++ | this manual |

## What next

- [Make a new game](new-game.md) of your own.
- [The editor in short](../editor.md), and every panel in [the live editor, in full](../../EDITOR.md).
- Something wrong? The status bar turns red on any problem; [Check your code](code-validation.md) shows where.
