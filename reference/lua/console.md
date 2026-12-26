# console

The developer console (Shift+` in developer builds) - your game's own cheat and test commands.

The developer console (khy/DevConsole.h, docs/SCRIPTING.md "The developer console"). Shift+` opens it in
developer builds; shipping builds (KHY_SHIPPING) have none, and these functions do nothing there. A script adds
commands with console.command(name, help, fn): typing "name a b" calls fn({"a", "b"}) and shows what it returns.
Flags (console.flag) are on/off switches such as god or infinite_time that the game's scripts read; switching one
fires the hook ConsoleFlag(name, on). Built-in commands: help, clear, fps, timescale, god, flag, lua, scene,
reset_progress, hitches, scenario (console.scenario: a test situation set up and measured with one command).


## console._register(name, help?)

Used by console.command; call console.command instead.

Adds the name and help line to the console's list; console.command (written in Lua) hooks your function to "ConsoleCommand:<name>" so a reloaded script takes it with it.
- `name` (string): The command, no spaces
- `help` (string, optional): One line shown by help

```lua
console.command("round", "Starts a new round", function(args) return "round " .. (args[1] or "1") end)
```

## console._scenario(name, help?)

Used by console.scenario; call console.scenario instead.

Adds the name and help line to the scenario list; console.scenario (written in Lua) hooks your function to "ConsoleScenario:<name>".
- `name` (string): The scenario, no spaces
- `help` (string, optional): One line shown by the scenario list

```lua
console.scenario("load", "N pieces in the barrow", function(args) fillBarrow(tonumber(args[1]) or 30) end)
```

## console.command(name, help?, fn)

Adds your own command to the developer console.

Typing "name a b" calls fn({"a", "b"}) and shows what it returns. A reloaded script takes its command with it. The help line may be left out: console.command(name, fn).
- `name` (string): The command, no spaces
- `help` (string, optional): One line shown by help
- `fn` (function): Runs with the words typed after the name; what it returns is shown

```lua
console.command("round", "Starts a new round", function(args) return "round " .. (args[1] or "1") end)
```

## console.flag(name, on?) -> on

Reads a console flag, or sets it when a second value is given.

Flags start off. Setting one fires the hook ConsoleFlag(name, on) for every script.
- `name` (string): The flag, e.g. "god" or "infinite_time"
- `on` (boolean, optional): Switch it on or off
- returns `on` (boolean): Whether it is on now

```lua
if console.flag("god") then health = maxHealth end
```

## console.isOpen() -> open

True while the console is open (the game should not read its keys then).

The console takes the keyboard while it is open.
- returns `open` (boolean): Open now

```lua
if console.isOpen() then return end
```

## console.print(...)

Writes a line in the console (several values are joined with spaces).

Each value goes through tostring.
- `...` (any): What to show

```lua
console.print("score", score)
```

## console.run(line) -> said

Types a line into the console as if a person had, and gives back what it said.

For scripts and tests; the line runs at once, built-in commands and the game's own alike.
- `line` (string): The command line, e.g. "god on"
- returns `said` (string): What the command printed (empty when nothing)

```lua
local said = console.run("timescale 0.5")
```

## console.scenario(name, help?, fn)

Adds a test situation that "scenario run" sets up and measures (frame, physics, GPU ms).

"scenario run name [seconds] [capped] a b" calls fn({"a", "b"}) to set it up, then measures it for the seconds (10 by default) after a 1 s warm-up and writes benchmark/scenario_name_<stamp>.json in the user data folder; KHY_SCENARIO=name:seconds runs it at start and quits. What fn returns is shown. A reloaded script takes its scenario with it.
- `name` (string): The scenario, no spaces
- `help` (string, optional): One line shown by the scenario list
- `fn` (function): Sets the situation up, with the words after the seconds

```lua
console.scenario("load", "N pieces in the barrow", function(args) fillBarrow(tonumber(args[1]) or 30) end)
```
