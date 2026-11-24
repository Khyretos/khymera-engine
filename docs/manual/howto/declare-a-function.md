# Declare a function and hook an event

A game's rules are Lua functions. You **declare** a function in a script, then tell the engine **when** to run it:
every frame, at a fixed rate, when a key is pressed, after a delay, or when something happens in the world (two
things touch, a zone is entered, a day starts). This guide shows each, with code you can paste.

**Where scripts live:** `games/<your game>/scripts/*.lua`. Every `.lua` file there loads at start, in name order, and
reloads the moment you save it.

## 1. Open the script

1. Open your game in the editor ([Open the editor](open-the-editor.md)).
2. In the activity bar, pick **Files**, then double-click `scripts/game.lua`. It opens in the **Code** tab.
   Or make a new file next to it, such as `scripts/rules.lua`.

```figure
src: ../media/howto/code-lightbulb.jpg
caption: A Lua script in the Code tab: colours, line numbers, and problems marked while you type.
alt: The editor's Code tab with enemy.lua open; a lightbulb in the gutter on line 3.
1 @ 24,5.4: The file's tab. A dot on it means it is not saved yet (++ctrl+s++ saves).
2 @ 31,16.5: `local function chase(speed)`: a function declared in this file.
3 @ 33,32: `hook.Add("Think", ...)`: run code every frame.
4 @ 23.6,12.6: A lightbulb: the checker found a typo it can fix. See [Check your code](code-validation.md).
```

## 2. Declare the function

```lua
-- A function only this file sees. Declare it before the code that calls it.
local function spawnCrate(pos)
  return physics.box { pos = pos, size = Vec(0.6, 0.6, 0.6), density = 150 }
end

-- Call it like any Lua function.
spawnCrate(Vec(0, 3, -4))
```

- `local function name(args) ... end` is the usual way. **Each script has its own globals**: a plain `function name()`
  in one file is not seen by another file.
- To share a function between files, put it in the `shared` table, which every script sees:

```lua
-- scripts/a_tools.lua (loads first: files load in name order)
shared.spawnCrate = function(pos)
  return physics.box { pos = pos, size = Vec(0.6, 0.6, 0.6) }
end

-- scripts/level.lua
shared.spawnCrate(Vec(2, 3, 0))
```

## 3. Make it run: hooks, keys and timers

The engine calls your function when you **hook** it to an event. `hook.Add(event, id, fn)`: the id names your hook,
so adding the same id again replaces it instead of doubling it, and `hook.Remove(event, id)` takes it off.

| I want it to run... | Write | Read more |
|---|---|---|
| once, when the game is ready | `hook.Add("Init", "setup", function() ... end)` | [Events](../../reference/lua-events.md#init) |
| every frame (looks, UI, following the camera) | `hook.Add("Think", "spin", function(dt) ... end)` | [Think](../../reference/lua-events.md#think) |
| at a fixed rate (game rules that must match on every machine) | `hook.Add("Tick", "rules", function(dt, tick) ... end)` | [Tick](../../reference/lua-events.md#tick), [Determinism](../../DETERMINISM.md) |
| when a key or button is pressed | `input.define(...)`, then `input.pressed(id)` in Think | [input](../../reference/lua/input.md) |
| after a delay, or again and again | `timer.Simple(2, fn)`, `timer.Create("spawn", 1, 0, fn)` | [timer](../../reference/lua/timer.md) |
| when two bodies touch | `hook.Add("Contact", "bonk", function(e) ... end)` | [Contact](../../reference/lua-events.md#contact) |
| when the player walks into an area | `hook.Add("ZoneEnter", ...)` | [Trigger areas](../../ZONES.md) |
| when my own event happens | `hook.Run("ScoreChanged", 10)` and `hook.Add("ScoreChanged", ...)` | [hook](../../reference/lua/hook.md) |

A whole example: a key that drops a crate, a timer that drops one every two seconds, and a sound when a crate lands hard.

```lua
-- scripts/crates.lua
local function spawnCrate(pos)
  return physics.box { pos = pos, size = Vec(0.6, 0.6, 0.6), density = 150 }
end

-- Your own action: C on the keyboard, X on a controller. Players can rebind it in Settings.
input.define("drop_crate", "Drop a crate", "C", "x")

hook.Add("Think", "drop_crate", function(dt)
  if input.pressed("drop_crate") then
    spawnCrate(player.position() + Vec(0, 3, 0))
  end
end)

-- One every two seconds, forever (0 repetitions = no end), from the sky above the middle.
timer.Create("rain_crates", 2, 0, function()
  spawnCrate(Vec(math.random(-5, 5), 8, math.random(-5, 5)))
end)

-- A thud when anything lands faster than 4 metres a second.
hook.Add("Contact", "thud", function(e)
  if e.speed > 4 then audio.play("sounds/thud.wav", { pos = e.pos }) end
end)
```

Save the file: the game reloads it within half a second. Its old hooks, timers and bodies are removed first, so
nothing doubles up. Press ++c++ in the game (click the view first, or ++ctrl+g++ for game input).

> [!TIP]
> In every Lua example in this manual, an engine function such as `physics.box` or `audio.play` is a link: click it
> to read what it takes and gives back. The [Lua API](../../reference/lua-api.md) lists them all.

> [!WARNING]
> Only call functions that exist. The checker marks a name the engine does not have, such as `physics.boxx`, and
> offers the closest real one ([Check your code](code-validation.md)). A loop that never ends is stopped by the
> engine's instruction budget, and a broken hook is skipped while the rest of the game keeps going.

## 4. A function in C++ (when Lua is not enough)

Most games never need this. When you do (a new kind of system, heavy maths on thousands of things each frame), a
game module adds Lua functions of its own. The steps, the rules and a test are in the
[C++ skill](../../skills/cpp-module/SKILL.md); the [cookbook's C++ page](../../cookbook/cpp.md) has working examples.

## What next

- [Check your code](code-validation.md) as you type.
- [Scripting in Lua](../../SCRIPTING.md): the whole story, including multiplayer (`sv_` scripts) and saving.
- The [cookbook](../../cookbook/index.md): tested recipes for input, cameras, enemies, pathfinding and more.
