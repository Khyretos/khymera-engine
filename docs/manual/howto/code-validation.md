# Check your code (validation)

The engine checks your scripts **before they run** and **while you type**. It finds syntax errors, engine functions
that don't exist (with "did you mean"), wrong argument counts, misspelled hooks, loops that can never end, and the
usual slips: typo'd globals, unused locals, unreachable code. The checker reads the script and never runs it, so it
can't hang or change anything.

## 1. While you type, in the Code tab

A moment after you stop typing, the open file is checked.

```figure
src: ../media/howto/code-problems.jpg
caption: Three problems in enemy.lua, found while typing, each underlined and listed in Problems.
alt: The Code tab with enemy.lua; squiggles under physics.boxx, player and while; the Problems panel lists three rows.
1 @ 29.3,10.1: A squiggle: amber for a warning, red for an error. `physics.boxx` is not an engine function.
2 @ 22.6,10.1: A lightbulb in the gutter: the checker knows the fix. Click it or press ++ctrl+period++.
3 @ 22.4,17.9: A red dot: an error on this line (`while true` with no way out never ends).
4 @ 28.6,70.3: **Problems** lists each one with its message, who found it and where.
5 @ 26.5,73.8: Show or hide errors and warnings; the numbers are how many.
6 @ 41.2,73.8: **Strict**: warnings count as errors. Zero warnings is the rule.
7 @ 86.3,79.2: **Where**: click the row to jump to that line.
8 @ 17.5,97: The status bar counts the open file's errors and warnings.
```

1. Hover a squiggle: its message and a short tip show.
2. Click a row in **Problems** to jump to the line.
3. Where there is a lightbulb, click it (or put the cursor on the line and press ++ctrl+period++). The fix is made as
   one edit, which ++ctrl+z++ undoes. A typo like `physics.boxx` becomes `physics.box`.
4. Save with ++ctrl+s++. The game reloads the script.

| Mark | Means |
|---|---|
| red squiggle, red dot | an error: the script would not load, or a line can't work |
| amber squiggle | a warning: probably a bug (unknown function, undefined variable) |
| faint underline | a hint: unused names, style |
| lightbulb | a quick fix is ready |

**The Source column** says who found each problem: `lua-check` (the Lua checker), `lua-runtime` (the running game
stopped a script), `json`, `yaml`, `markup`, `rcss` (the Code tab's own checks), `log` (a module logged it), or a
language server (`clang`, `Lua`). JSON, YAML, RML and RCSS files are checked as you type too.

## 2. Check every script at once

In **Problems**, press the checklist button (**Check all scripts**), or pick "Check All Scripts" in the command
palette (++ctrl+shift+p++). It checks every `.lua` in the game's folder and lists what it finds.

```figure
src: ../media/howto/problems-panel.jpg
caption: The Problems panel on its own: filters, strict mode, and one row per problem with a count.
alt: The editor's Problems panel listing warnings and errors with Source, Module and Where columns.
```

## 3. On the command line and in CI

```bash
kke_lua_check games/my_game/scripts              # every .lua under the folder
kke_lua_check games/my_game/scripts --strict     # warnings count as errors (what CI runs)
kke_lua_check a.lua --json                       # {"diagnostics": [...]} for other tools
kke_lua_check --codes                            # every code (K101, L113...) with its tip
```

It prints one problem per line, like a compiler, then a count, and exits with 0 when there are no errors:

```text
games/my_game/scripts/main.lua:12:11: warning: physics.boxx is not an engine function; did you mean physics.box? [K101]
1 file: 0 errors, 1 warnings, 0 notes
```

`tools/check_game my_game` goes one step further: it runs the game for a few seconds with no screen and prints OK or
FAILED with every script error.

## 4. While the game runs

The running game has its own guards: an instruction budget per call (a loop that never ends is stopped), a memory
cap, and a broken hook is skipped while everything else keeps going. When a guard stops a script, Problems shows it
as `lua-runtime` (codes R001 to R004) with the file and line. **Pause on error** in Problems pauses the game when a
new error comes in, so you can look.

> [!NOTE]
> With `lua-language-server` or `clangd` on your PATH, the Code tab starts it the first time a file of its language
> opens. Its problems join the squiggles, and its completion comes first. The engine's whole Lua API is given to it,
> so `physics`, `hook` and `Vec` are known, with their docs.

## Read more

- [Checking Lua scripts](../../LUA_CHECK.md): every option, the JSON, the codes.
- [The editor](../../EDITOR.md#code-tab): the Code tab and the Problems panel in full.
