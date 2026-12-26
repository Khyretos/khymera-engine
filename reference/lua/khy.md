# khy

The basics every script has - logging, the game clock and run switches.

The engine's own few functions. Plain print also works and goes to the same log.

## khy.clockMs() -> ms

Wall-clock milliseconds, to time work inside one frame.

Milliseconds on a steady wall clock with an arbitrary start; only differences mean anything. khy.time does not move inside a frame and scripts have no os.clock, so use this to time loading or building steps.
- returns `ms` (number): Milliseconds, steady clock

```lua
local t0 = khy.clockMs(); build(); khy.log("built in", khy.clockMs() - t0, "ms")
```

## khy.dt() -> dt

Seconds the last frame took (the step Think gets).

The time step of the current frame in seconds, the same number Think receives. Inside Tick use Tick's own dt instead.
- returns `dt` (number): Seconds

```lua
local speed = 2 -- metres per second
hook.Add("Think", "move", function() x = x + speed * khy.dt() end)
```

## khy.exported() -> exported

True in a game made with File > Export Game.

True when the game runs from an exported folder (what a player gets), false while you make it. For help text
and notes meant only for the maker.

- returns `exported` (boolean): True in an exported game

```lua
if not khy.exported() then khy.log("edit scripts/game.lua and save to change the level") end
```

## khy.gameName() -> name

This game's own name, for headings that must say the player's game.

The game's name: the "title" in its game.json, else the name of its folder. For help cards, headings and
end screens, so a copy of a starter kit says the new game's name and not the program it runs in.

- returns `name` (string): The game's name

```lua
ui.text(card, "title", khy.gameName())
```

## khy.keep(kept?) -> kept

Keeps a plain table across khy.restart, or reads it back (an empty table before any).

khy.keep{seed = 42, teams = 4} keeps the table in the game: numbers, text, true/false and tables of them.
khy.keep() returns it. A round's setup (a lobby's map seed, a team count) survives the restart this way.

- `kept` (table, optional): The table to keep; none reads it
- returns `kept` (table|nil): The kept table, when called with none

```lua
local setup = khy.keep(); local seed = setup.seed or 1
```

## khy.log(...)

Writes its arguments to the game's log and console, like print.

Joins its arguments with spaces (each through tostring) and writes the line to the log, tagged with the script's name. Shows in the F1 console and in the log file.
- `...` (any): Anything; tables print as their address

```lua
khy.log("score", score, "lives", lives)
```

## khy.option(name) -> value

Reads a run switch KHY_OPTION_<NAME> from the environment (developer builds).

The text of the environment variable KHY_OPTION_<NAME> (the name upper-cased), or nil when it is unset or empty.
Lets a test, benchmark or comparison run switch a game's scripts without editing them (docs/TEST_HARNESS.md).
Developer builds only: shipping builds of a game do not have khy.option.

- `name` (string): Letters, digits and _ only: "crowd_size" reads KHY_OPTION_CROWD_SIZE
- returns `value` (string|nil): The variable's text, or nil

```lua
local n = tonumber(khy.option("crowd_size")) or 200
```

## khy.proofRun() -> on

True in a test or filming run (developer builds); a game skips its story intro then.

True when the run was started to test or film something: KHY_SCENARIO, KHY_INPUT_PLAYBACK, KHY_SHOTS,
KHY_QUIT_AT_FRAME, KHY_SKIP_INTRO or KHY_OPTION_PROOF is set (and not "0"). A game's story intro (a wake-up,
a cutscene that moves the player) stays off then, so a test starts where it put the player (G654).
Developer builds only, like khy.option.

- returns `on` (boolean): true in a test, scenario or proof run

```lua
if khy.proofRun() then skipIntro() end
```

## khy.quit()

Closes the game after this frame (developer builds; a tour's or test's end).

Asks the window to close; the game shuts down cleanly after the frame, as if its window were closed.
For runs that end themselves: a camera tour, a test, a benchmark (docs/TEST_HARNESS.md). Developer
builds only, like khy.option: a shipped game quits from its menu.


```lua
if khy.option("tour") then khy.quit() end
```

## khy.restart()

A new round: every script loads again at the start of the next frame.

Everything the scripts made (walls, crates, the HUD) is made again. It takes effect after the frame, never
inside the script that asked. khy.restarts counts them; khy.keep carries a table across. (Once Chaos Buddies' cb.restart.)


```lua
if allDown then khy.restart() end
```

## khy.restarts() -> n

How many khy.restart so far (0 in the first round).

A script that keeps something in shared across its own reload starts it empty when the number changed,
so a new round starts clean.

- returns `n` (integer): Restarts so far

```lua
if khy.restarts() ~= lastRound then slots = {} end
```

## khy.time() -> seconds

Seconds since the game started; timers run on this clock.

The game's total time in seconds (the frame's totalTime), the clock timers run on.
- returns `seconds` (number): Seconds since start

## khy.timeScale(scale?) -> scale

Game speed against the clock (1 normal, 0.25 slow motion); give a number to set it.

Slow motion (below 1) or fast forward (above 1) for the whole game, as a replay of a hit does (Application::setTimeScale). Returns the speed now.
- `scale` (number, optional): 0.05..4; left out only reads
- returns `scale` (number): The speed now

```lua
if input.pressed("slow") then khy.timeScale(khy.timeScale() < 1 and 1 or 0.25) end
```
