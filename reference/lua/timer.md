# timer

Run a function later, once or again and again, on the game clock.

Timers on the script clock (khy.time). A script's timers go away when it is reloaded or unloaded. Due timers run in the order they were due.

## timer.Create(name, delay, reps, fn)

A named timer that runs fn every delay seconds, reps times (0 = forever).

Starts (or restarts, if the name is taken) a timer that calls fn after delay seconds, then again every delay seconds, reps times in all; reps 0 repeats until timer.Remove.
- `name` (any): The timer's name, for Remove and Exists
- `delay` (number): Seconds between runs (non-numbers count as 0)
- `reps` (integer): How many times; 0 = forever (non-numbers count as 1)
- `fn` (function): What to run

```lua
timer.Create("spawner", 2, 0, function() play.spawn("crate", Vec(0, 5, 0)) end)
```

## timer.Exists(name) -> running

Whether a timer with this name is still going.

True while a timer made with timer.Create under this name has runs left.
- `name` (any): The timer's name
- returns `running` (boolean): True if it exists

## timer.Remove(name)

Stops the named timer.

Stops and forgets the timer. Nothing happens if there is none.
- `name` (any): The timer's name

## timer.Simple(delay, fn)

Runs fn once, delay seconds from now.

Calls fn once after delay seconds. It has no name, so it can't be removed; use timer.Create for that.
- `delay` (number): Seconds from now (non-numbers count as 0)
- `fn` (function): What to run

```lua
timer.Simple(3, function() play.say("Go!") end)
```
