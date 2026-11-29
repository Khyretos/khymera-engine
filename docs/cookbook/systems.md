# Game systems

Six recipes for the parts of a game that aren't the game itself, and that
every game needs sooner or later: saving, rules, a run the game can prove,
the window, the settings players turn on so they can play at all, and the
editor driven from a script.

## Save and load

`saves.write` puts a table in a slot with a title and the play time;
`saves.read` gives it back. **K** saves where you are, **U** loads it: walk
about between the two and the load puts you back.

![The starter level](media/saves.jpg)

```lua title="saves.lua"
--8<-- "docs/cookbook/recipes/saves.lua"
```

[Download saves.lua](recipes/saves.lua){ .md-button }

A game changes what it saves as it grows. `saves.version` stamps each save,
and `saves.migrate(n, fn)` says how a version `n` save becomes version
`n + 1`: an old save is brought up to date as it loads, one step at a time,
and a save from a newer game than this one is refused rather than read
wrongly. A write is one transaction: a crash halfway leaves the old save.
Everything else (the cloud, the format) is in [Saving games](../SAVING.md).

## Rules the game keeps

Some things must always hold: you fly only with fuel, a guard on duty
stays at the gate, nobody sprints in the market hall. Written as rules,
they are checked in one place, every frame, and they say *why* when they
break. The game only says how things are (`rules.set`).

![The market hall's red floor and roof](media/rules.jpg)

```lua title="rules.lua"
--8<-- "docs/cookbook/recipes/rules.lua"
```

[Download rules.lua](recipes/rules.lua){ .md-button }

`rules.check(facts)` asks about facts that aren't so, before anything
happens: can I take off now? `rules.limit` is the short form of "stays
between". A game's rules can live in a file: a `game_rules.json` (or
`.yml`) next to the scripts loads by itself, on the server too, so a
designer changes them without touching a script.

## A run the game can prove

Run to the flag. The time is **claimed** on the replay, and the replay is
saved. Played back, the game must make the same claim on the same tick or
the run doesn't count: a leaderboard can trust a time without trusting
the player's machine.

![A flag at the far wall](media/replay.jpg)

```lua title="replay.lua"
--8<-- "docs/cookbook/recipes/replay.lua"
```

[Download replay.lua](recipes/replay.lua){ .md-button }

Play a saved run back and check it:

```sh
KHY_REPLAY=replays/flag_run.khyreplay KHY_REPLAY_VERIFY=verdict.json ./games/starter_game
```

The verdict says whether it played to its end with every state check and
every claim the same, and if not, the first frame where it went another
way. Claim only from `Tick`, never from a timer or a menu: those don't run
on the same tick in a replay. See [Determinism](../DETERMINISM.md).

## The window

Which monitor the game is on, and fullscreen or not: **P** switches
fullscreen, **O** moves the game to the next monitor.

```lua title="window.lua"
--8<-- "docs/cookbook/recipes/window.lua"
```

[Download window.lua](recipes/window.lua){ .md-button }

`window.fullscreen(on)` answers with what the system did, which isn't
always what was asked: a desktop without a window manager keeps the game
in a window.

## Settings players need

Some players can't play a game that flashes, can't tell red from green, or
can't see the screen at all. What they turned on in Settings (LANGUAGE AND
ACCESSIBILITY) is there for the game to respect. Here an alarm lamp
flashes, unless the player asked for less motion; two keys lie on the floor
in colours that stay apart for each kind of colour blindness, bigger and
brighter with high contrast; and picking one up is said aloud to a screen
reader.

![Two keys and an alarm lamp](media/accessibility.jpg)

```lua title="accessibility.lua"
--8<-- "docs/cookbook/recipes/accessibility.lua"
```

[Download accessibility.lua](recipes/accessibility.lua){ .md-button }

The engine already does its part: with less motion, camera shake and
motion blur are off; the colour-blind filter, the menu size and the
captions' size apply to everything. A game's part is its own choices: what flashes, which colours
mean something, what a blind player needs to hear. See
[Accessibility](../ACCESSIBILITY.md).

## Editing from a script

The live editor's edits (move a model, recolour a light, undo, save) are
open to scripts too, the same edits the inspector makes, so a tool or a
test can make them. The script places a figure and a lamp; **E** moves
the figure and turns the lamp blue, **Z** undoes, **Y** redoes and **P**
saves.

![A figure and a lamp, edited from a script](media/editing.jpg)

```lua title="editing.lua"
--8<-- "docs/cookbook/recipes/editing.lua"
```

[Download editing.lua](recipes/editing.lua){ .md-button }

An edit is saved under a key that names the script and the how-manyth
model or light it placed (`editing.lua#1`), into `editor_placed.json`
next to the scripts. The next start finds the same model and puts it where
you left it: the saved edit wins over the script's numbers. Developer
builds only (the editor isn't in a shipped game). See
[Editor](../EDITOR.md).

## Wrapping an engine function

Engine tables are read-only to your script, so `physics.box = ...` is an error. Keep the original in a local and call it
from your own function: the change is yours alone. `recipes/wrap_engine_function.lua` shows it, and
[Override and plug in](../OVERRIDE_AND_PLUG_IN.md) lists every other way (hooks, shared code, replacing a C++ function,
modules and backends).

```lua title="wrap_engine_function.lua"
--8<-- "docs/cookbook/recipes/wrap_engine_function.lua"
```

[Download wrap_engine_function.lua](recipes/wrap_engine_function.lua){ .md-button }

## A goal menu for a gamepad

A child picks what the game is about, and the game's rules are made: race, collect things, break things, break the city, beat the
enemies, or just play. Six inputs only (the d-pad, A and B; arrows, Enter and Escape on a keyboard), no typing: numbers step with left
and right, names come from a list the game gives. `kidsmenu.view()` is the table to draw, `kidsmenu.input("accept")` is one press,
and `kidsmenu.save` writes the game it made for `process.load` (see [Game processes](../PROCESS.md)).

```lua title="kids_goal_menu.lua"
--8<-- "docs/cookbook/recipes/kids_goal_menu.lua"
```

[Download kids_goal_menu.lua](recipes/kids_goal_menu.lua){ .md-button }
