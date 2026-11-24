# Make a new game

Every new game starts as a copy of the **starter template** (`games/template/`): a character that walks, runs,
jumps, vaults and climbs, a small level and crates to push. Its level and rules are Lua files you change while it runs.

## From the editor

```figure
src: ../media/howto/projects.jpg
caption: New game sits next to the search box on the Projects page.
alt: The Projects page with the New game button next to the search box.
1 @ 42.4,11.5: Press **New game**, type a name such as `my_racer`, and press **Make**.
2 @ 25,30: The new game is picked in the list. Build it, then double-click it.
```

1. Open the Projects page (`./kke editor`, or **File > Projects**, ++ctrl+shift+o++).
2. Press **New game**. Type a name: lower-case letters, digits and `_`, like `my_racer`.
3. Press **Make**. It copies `games/template` to `games/my_racer`, names the window after it and adds it to the build.
4. Build it: `./kke build my_racer`.
5. Double-click it in the list. It opens with the editor around it, and its Files view shows its folder.

## From the command line

```bash
./kke new my_racer          # the same as the New game button
./kke build my_racer        # build only this game
./kke game my_racer         # run it; ./kke editor my_racer opens it in the editor
tools/check_game my_racer   # runs it for a few seconds with no screen: prints OK or FAILED
```

## What is in the folder

```text
games/my_racer/
  game.json        the game's name, version and the modules (lego pieces) it uses
  scripts/         Lua: game.lua builds the level, guide.lua shows the card in the corner
  ui/              screens: .rml pages and .rcss styles (HTML and CSS look-alikes)
  assets/          the game's own models, sounds and textures
  animation/       its own animation files
  src/main.cpp     the small C++ program that starts the game with its modules
  docs/            its own notes
  IDEA.md          what the game is meant to be
  TASKS.md         its task list
  README.md        how it works, for people and AI
```

More about each file: [Projects: what a game folder is](../projects.md).

> [!TIP]
> Open `scripts/game.lua`, change a number (the size of a block, a colour) and save. The running game reloads the
> script within half a second and rebuilds what it made, so nothing doubles up.

## What next

- [Declare a function and hook an event](declare-a-function.md): make something happen every frame, on a key or on a timer.
- The [tutorials](../../tutorials/index.md) grow this game: walk around, break things, script a pickup, add sound.
