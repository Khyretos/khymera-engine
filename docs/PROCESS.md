# Game processes (the `process.*` API)

A game process is the story of one game as a small diagram: *start, walk into the goal, collect two coins, win*.
The file is `process.gpmn.json` next to `game.json` (format: [plan, section 6](plans/gpmn.md)). The engine checks it
before it runs: a diagram that can never be finished, or has a step missing a setting, is refused with a message in
plain words. While it runs, the tokens (where the player is in the story) move only when the game ticks, so a replay
or a save slot continues the same way.

```lua
p = process.load("process.gpmn.json")            -- the id, or nil and why (a diagram with an error is refused)

process.onStep(p, function(kind, s)              -- what Do, Generate, Camera, Rule and Table steps do here
  if kind == "do" and s.call == "cheer" then ui.toast("Well done!") end
  return true                                    -- or: return false, "why it failed" (a Recover edge may take it)
end)

zone.add{ name = "goal", pos = Vec(0, 1, 0), size = Vec(2, 2, 2) }   -- Area events need nothing more
function coinPicked() process.signal(p, "collect", "coin") end   -- call it where your game picks a coin up

hook.Add("ProcessEnter", "log", function(e) print("now at", e.node) end)
hook.Add("ProcessEnd",   "log", function(e) print("game", e.outcome) end)   -- "win" or "lose"

process.start(p)
```

## What happens by itself

* **Timer** events wait on the game's clock.
* **Area** events: a *player* walking into the zone whose name is in the node's `zone` setting.
* Every other event waits for a call: `process.signal(p, kind, key, amount, total)`, with kind `collect` (key: the item),
  `defeat` (the group), `destroy` (the set; give `total`, its size, when the goal is a percent) or `message` (the name).
  Your game already knows when a coin is picked up or a wall breaks; one line in that hook tells the process.
* `process.fail(p, "die")` (or `"timeout"`, `"error"`): a step with a matching Recover edge takes it; if none does, the
  game is lost. A step function that returns `false` is an `"error"`.
* `process.needsDone(p, nodeId)`: the engine checked a Needs group's dependency graph and its goal is reached.
* `process.fact(p, "score", 12)`: the numbers that Either, Any and Loop conditions read (`score >= 10`).

## Saving

`process.save(p)` gives text to keep in a save slot; `process.restore(p, text)` puts the tokens, counters, timers and
facts back (false and why when the text does not fit the diagram).

## All the functions

`process.load`, `start`, `signal`, `fail`, `needsDone`, `fact`, `onStep`, `running`, `outcome`, `tokens`, `save`,
`restore`, `destroy`, `exists`. The hooks are `ProcessEnter {process, node}` and `ProcessEnd {process, outcome}`; they
arrive after the call that caused them has returned. In C++: `kke/ProcessRun.h` (the interpreter, testable without a
window) and `kke/ScriptProcess.h`.
