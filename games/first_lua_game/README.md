# Your first game in Lua: break the targets

A complete little game, written only in Lua, that runs inside khy_demo:
eight breakable targets on posts, started and stopped at a stand in the world, 45 seconds, a score, a HUD and
a results screen with a "Play again" button. No C++ and no rebuild.

It is the starting point for **small arcade games made only of scripts**:
shooting galleries, time attacks, score chasers, any "start a round, beat
the clock, see your score" game. It shows the whole loop of a game in one
230-line file: settings, a button in the world to start and stop it, a HUD, spawning, a clock,
scoring from an engine event, a results screen and a saved best score.

![Break the targets in khy_demo: the HUD at the top, targets on pedestals](screenshot.png)

## Run it

The two files in `scripts/` are not a game of their own: they are copied
into khy_demo's `bin/runtime/scripts/` folder by
[games/showcase/CMakeLists.txt](../showcase/CMakeLists.txt) (when
`ENGINE_ENABLE_LUA` is on), and khy_demo's `ScriptModule` runs every
script there.

The targets are breakables: FEMFX ones in the FEMFX build, rigid pieces
on Jolt otherwise (docs/BREAKABLES.md "Without FEMFX"), so it runs in the
default build too. Bullets from the firing range's guns wear and break the
Jolt ones the way they break the destruction demo's walls
(`khy/BulletDamage.h`). A build with neither has no `breakable` table;
the stand then says so on the HUD (`start()` checks `if not breakable`)
instead of starting a round.

```sh
cmake --workflow --preset everything
cd build/bin && ./games/khy_demo
KHY_SKIP_INTRO=1 ./games/khy_demo       # skip the engine's logo intro
```

To change the game while it runs, point the demo at this folder (khy_demo's
own `toys.lua` is then not loaded):

```sh
KHY_SCRIPTS_DIR=<repo>/games/first_lua_game/scripts ./games/khy_demo
```

Edit `targets.lua`, save, and it reloads by itself.

## Controls

Click the view to take control of the mouse.

| Action | Keyboard and mouse | Controller |
|---|---|---|
| Start a round at the green stand (you begin in front of it) | E | Y |
| Stop the round (the stand is red while it runs) | E at the stand, or walk 40 m away | Y |
| Shoot | left mouse button (a gun from the bench, or the demo's own shot) | RT |
| Close the results | they close by themselves after 8 s, or click Close | - |
| Reload a gun | F (nothing to pick up in reach) | X |

There is no key that starts it from anywhere (Kees 2026-11-15: start and
stop "by pressing a button in the game, not triggering it with a
keypress", and always have a way out).

Moving and looking are khy_demo's own controls (WASD and the mouse, or
the sticks); see [games/showcase/README.md](../showcase/README.md).

## How it plays

1. You begin at the green stand behind the firing range bench's south end
   (walked away? the map, M); press E when the prompt shows, or tap it on a
   phone. Eight
   targets appear in two rows down the range, 8 to 14 m out, each on a
   post. The stand turns red: E there stops the round.
2. Shoot them. Each broken target scores its points plus 5 for every
   whole second left, and adds 2 seconds to the clock.
3. The round ends when the clock reaches 0 ("Time!") or every target is
   down ("All targets down!"). The results show the score, how many
   targets for how many shots (accuracy), and your best score.

| Target | Material | Size (m) | Points |
|---|---|---|---|
| Glass pane | glass | 0.7 x 0.7 x 0.06 | 150 |
| Stone block | stone | 0.55 cube | 100 |
| Wooden beam | wood | 0.8 x 0.35 x 0.35 | 120 |
| Ice block | ice | 0.5 cube | 80 |

The four kinds repeat in that order across the eight targets.

## How it works

Read [scripts/targets.lua](../showcase/scripts/targets.lua) from top to bottom; it
is about 230 lines. Here is what each part does and which engine table it uses
(the full API is in [docs/SCRIPTING.md](../../docs/SCRIPTING.md)).

### The frame

The script has no loop of its own. ScriptModule runs the file once when
it loads it (which defines everything and registers hooks), then calls
the hooks: `Think` every frame, `Break` when a breakable the script made
comes apart, and the timer's function every 0.1 s during a round. A
small state machine in the local `state` (`idle`, `playing`, `done`)
decides what those hooks do.

### Settings first

`ROUND_SECONDS`, `TARGETS`, `BONUS_SECONDS` and the `KINDS` table
(material, sound, size, points) are at the top, then where the stand is
(`STAND`) and which way the targets go from it (`AHEAD`). Change a number,
save, press E at the stand again.

### A button in the world

```lua
standButton = button.add { pos = STAND, reach = 2.2, label = "Start target practice", press = pressStand }
```

`button.add` puts a button at a spot in the world (`khy/WorldButtons.h`):
within 2.2 m of it the engine shows "E Start target practice" low in the
middle of the screen, and a press of interact (E, Y on a controller) runs
`pressStand`. That starts a round, or stops the one running:
`button.label` changes the words to "Stop target practice" and
`buildStand()` turns the cap red. What the stand looks like is two
`physics.box` boxes (`static = true`): the engine only does the "in reach,
show the prompt, run it" part. The `Think` hook ends a round when you walk
more than 40 m off, closes the results after 8 s, shows the board only
near the stand, and counts a shot on every press of khy_demo's own `fire`
action.

### The HUD

The HUD is [scripts/targets_hud.rml](../showcase/scripts/targets_hud.rml), an RmlUi
document (HTML-like markup with CSS-like styles). `ui.load` opens it and
returns a handle; `ui.text(hud, id, text)` fills in the numbers,
`ui.class(hud, id, class, on)` turns the red "low time" style (under 10
seconds) and the results panel on and off, `ui.rml` puts a button
picture in the hint line, and `ui.onClick(hud, "again", start)` runs
`start` when "Play again" is clicked. The `<prompt action="..."/>` tags
in the document show the key or pad button of whatever device the
player is holding, and redraw by themselves when it changes. The body has
`pointer-events: none` so clicks go through to the game; only the results
panel takes them.

Every `ui.*` call is guarded (`if hud then ... end`), so the game still
runs, without a HUD, in a build with no UI.

### Targets

`start()` places them from the stand: `AHEAD` (down the range), a side
vector at right angles to it, then target `i` at `(i - 4.5) * 1.15` m to
the side and `8 + ((i * 7) % 5) * 1.5` m out. Each is a post and a
breakable:

```lua
local post = physics.box { pos = at + Vec(0, 0.45, 0), size = Vec(0.2, 0.9, 0.2), static = true, color = Vec(0.32, 0.33, 0.36) }
local id, why = breakable.box { pos = top, size = kind.size, material = kind.material }
```

`breakable.box` returns an id, or nil and a reason (the script prints it
and carries on). The ids go in the `targets` table (id to kind and
position) and the posts in `posts`, so `clear()` can remove everything
the last round made with `breakable.remove` and `physics.remove`.

### Scoring

The engine checks every frame whether a script's breakable came apart and
then runs the `Break` hook with its id. The hook looks the id up in
`targets`; if it is a live target during a round it adds the points and
the time bonus, plays `audio.impact(pos, sound, 1.0)` where it broke, and
marks it `false` (counted, but kept in the table so `clear()` still
removes its pieces). The last target ends the round.

### The clock

```lua
timer.Create("targets.clock", 0.1, 0, function() ... end)
```

A named timer that fires every 0.1 s and repeats forever (0 repetitions
means no limit) until `finish()` calls `timer.Remove("targets.clock")`.
Each tick takes 0.1 from `timeLeft` and refreshes the HUD.

### Saving

The best score survives quitting: `store.load("targets.best", 0)` when
the script starts (0 the first time), `store.save("targets.best", best)`
when a round beats it. It lands in `save/scripts.db` next to the game (a
SQLite file, [docs/STORAGE.md](../../docs/STORAGE.md)).

### Sharing with other scripts

Each script's globals are private. The best score and the target
positions go into `shared`, the one table every script can read.
`hook.Add("TargetsStart", ...)` and `"TargetsStop"` let another script
(or the console) start or stop a round with `hook.Run("TargetsStart")`.
`shared.targetsStand` and `shared.targetsAhead`, set by a script that
loads first, move the stand.

## Design decisions

- **Lua only.** The game is scripts on top of khy_demo, so it needs no
  build step and shows that a whole game loop fits in Lua (AGENTS.md:
  "Lua first").
- **Score from the engine's `Break` event, not from hits.** The script
  never ray casts: it scores when the physics says a target broke, so
  what counts is what you see.
- **Ids stay in the table after a break** (`targets[id] = false`), so the
  next round's `clear()` removes the broken pieces too (the comment in
  `Break` says so).
- **Guards for optional modules.** `hud`, `store` and `audio` are checked
  before use, so the script survives a build without them. (`breakable`
  is not guarded: see "Run it".)
- **Sharing on purpose.** Globals are per script; `shared` and `hook.Run`
  are the two doors between scripts (commit "Lua v2: per-script
  globals").

## Tuning

| What | Where | Effect |
|---|---|---|
| `ROUND_SECONDS` (45) | targets.lua | round length |
| `TARGETS` (8) | targets.lua | how many targets |
| `BONUS_SECONDS` (2) | targets.lua | time added per target |
| `KINDS` | targets.lua | material, sound, size and points of each kind |
| `math.floor(timeLeft) * 5` | `Break` hook | the speed bonus per target |
| `8 + ((i * 7) % 5) * 1.5`, `1.15` | `start()` | how far out and how far apart targets stand |
| `STAND`, `AHEAD` | targets.lua | where the stand is, which way the targets go |
| `LEAVE_METRES` (40), `RESULTS_SECONDS` (8), `SHOW_HUD_METRES` (12) | targets.lua | walking off ends a round; the results close; the board shows near the stand |
| `timeLeft < 10` | `refresh()` | when the clock turns red |

## Engine features it uses

| Feature | Lua table | Doc |
|---|---|---|
| Buttons in the world | `button.add`, `button.label` | [SCRIPTING.md](../../docs/SCRIPTING.md) |
| The demo's actions | `input.pressed`, `input.held` | [SCRIPTING.md](../../docs/SCRIPTING.md), [INPUT.md](../../docs/INPUT.md) |
| RmlUi documents and button prompts | `ui.load`, `ui.text`, `ui.class`, `ui.rml`, `ui.onClick` | [SCRIPTING.md](../../docs/SCRIPTING.md) |
| Breakables (FEMFX or Jolt) and the `Break` hook | `breakable.box`, `breakable.remove` | [SCRIPTING.md](../../docs/SCRIPTING.md), [PHYSICS_BRIDGE.md](../../docs/PHYSICS_BRIDGE.md) |
| Timers and hooks | `timer.Create`, `timer.Remove`, `hook.Add`, `hook.Run` | [SCRIPTING.md](../../docs/SCRIPTING.md) |
| Impact sounds | `audio.impact` | [AUDIO.md](../../docs/AUDIO.md) |
| Where the player is | `player.position` (khy_demo), else `camera.target` | [SCRIPTING.md](../../docs/SCRIPTING.md) |
| Saving | `store.load`, `store.save` | [SCRIPTING.md](../../docs/SCRIPTING.md) "Saving", [STORAGE.md](../../docs/STORAGE.md) |
| Sharing between scripts | `shared` | [SCRIPTING.md](../../docs/SCRIPTING.md) |

## Assets

None of its own: the targets are breakable boxes made from material
presets, the stand and posts plain boxes, the sounds are synthesised impacts, and the HUD uses
khy_demo's fonts. No Synty packs.

## Make a game like this

1. For a new game, start from the starter template instead of khy_demo:
   `tools/new_game my_game` (see [games/template](../template/README.md)).
   Copy `targets.lua` and `targets_hud.rml` into
   `games/my_game/scripts/`.
2. The starter game defines the `fire` action (left mouse, RT) but
   nothing shoots when you press it: add a shot from a recipe in
   [docs/cookbook/recipes](../../docs/cookbook/recipes/) such as
   `shooter.lua` (which uses `fire`) or `throw.lua`.
3. Move the stand: set `STAND` and `AHEAD` (or `shared.targetsStand`)
   to a clear spot in your level. Without `player.position` in your game,
   the button measures from the camera's target.
4. Keep the shape: settings at the top, `start()`, `finish()`, a
   `refresh()` that writes the HUD, a state variable, and hooks that only
   act in the right state.
5. Check it headless with `tools/check_game my_game` (it prints OK or
   FAILED).

Pitfalls:

- Keep every id you create, so the next round can remove it; a script
  can only change what it made itself.
- Name timers and hooks with a prefix (`targets.clock`, `targets.hit`) so
  they do not clash with another script's.
- `input.pressed("fire")` counts presses, but khy_demo keeps firing (4
  shots a second) while the button is held. The Think hook counts shots
  the same way: one on the press, then one every 0.25 s while
  `input.held("fire")`, so the accuracy matches what flew.

## Files

| File | What is in it |
|---|---|
| [scripts/targets.lua](../showcase/scripts/targets.lua) | The whole game: settings, input, HUD updates, spawning, clock, scoring, saving |
| [scripts/targets_hud.rml](../showcase/scripts/targets_hud.rml) | The HUD and results panel (RmlUi) |
| [screenshot.png](screenshot.png) | The picture above |
