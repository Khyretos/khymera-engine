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
* A Recover way that comes back to the goal it left (respawn, back to the entrance) finds the goal's count as it was:
  falling off does not mend the buildings already down. It also stays in that goal's First race, so the clock still
  cancels it (lesson `process/falling-off-does-not-mend-the-city`).
* `process.needsDone(p, nodeId)`: the engine checked a Needs group's dependency graph and its goal is reached.
* `process.fact(p, "score", 12)`: the numbers that Either, Any and Loop conditions read (`score >= 10`).

## A whole game made this way

[games/break_the_city](../games/break_the_city/README.md) (task 209h) is a game whose story is only its
diagram: a generated city checked by a rule book, half of it to bring down in three minutes, a respawn
when you fall. Its script answers the Generate and Do steps and signals what happens; the diagram decides
who wins. The editor's Projects page marks such games "(game process)" and says whether they can be finished.

## Saving

`process.save(p)` gives text to keep in a save slot; `process.restore(p, text)` puts the tokens, counters, timers and
facts back (false and why when the text does not fit the diagram).

## All the functions

`process.load`, `start`, `signal`, `fail`, `needsDone`, `fact`, `onStep`, `running`, `outcome`, `tokens`, `save`,
`restore`, `destroy`, `exists`. The hooks are `ProcessEnter {process, node}` and `ProcessEnd {process, outcome}`; they
arrive after the call that caused them has returned. In C++: `khy/ProcessRun.h` (the interpreter, testable without a
window) and `khy/ScriptProcess.h`.

## The editor

**View > Game process** (the Graph view's tab) draws a diagram in our own shapes: circles for events (the start, the ends, an area, a
collect, a timer), rounded boxes for steps (do, generate, camera, rule, table), diamonds for gateways (either, all, any, first) and a
frame for an act (double-click it to look inside; **Out of act** goes back). The nodes lay themselves out, what comes first on the left;
**Tidy** keeps that layout in the file, and the layout is only a view: the meaning is the nodes and ways.

* **The bar** under the toolbar is green when the game can be finished and red with the first problem in plain words when it cannot. It
  checks at every change; the list on the right has all of them, and a click on one picks its node.
* **Add and join**: pick a kind and press Add (with a node picked, the new one is joined after it), or drag from one node to another.
  A way that makes no sense ("A game cannot go back into Start", "A way cannot cross the edge of an act") is refused and says why.
  **Next way is a Recover way** draws the dashed red way a step takes when it fails.
* **Picked node**: its settings (numbers by stepper, text by field) and its ways, each with a button to take it away; a way out of an
  either, an any or a loop can carry its condition.
* **Undo and redo** (Ctrl+Z, Ctrl+Y), **Save** (Ctrl+S) to the path box, **Samples** (a good game and a broken one to learn from).
* **Kids mode**: big shapes, plain words ("Get 3 coin", "Wait 30 seconds"), only the kinds a child needs, and no text fields.
* **Watch a running game**: when a script has loaded a process (`process.load`), **Watch** shows its diagram with the path travelled ringed
  green and the tokens pulsing; a won or lost game says so.

Picture runs: `KHY_EDITOR=1 KHY_EDITOR_PROCESS=sampleBroken,kids KHY_SHOTS=60:process.png ./khy editor` (the actions are new, open,
save, undo, redo, tidy, kids, up, fit, sampleGood, sampleBroken, watch; `KHY_EDITOR_RUN="120:process.watch"` watches the
first process a script loaded, once it has); `KHY_PROCESS_FILE` opens a file. In C++ the same edits are
`khy/ProcessEdit.h` (`ProcessEdit`, `layoutProcess`), testable without a window.

## The kids' menu

`kidsmenu.*` (C++: `khy/KidsMenu.h`) is a goal menu a child can drive with a gamepad alone. Six inputs: up, down, left, right, accept, back.
No text entry: numbers step with left and right (and stop at their limits), names come from lists your game gives with
`kidsmenu.names("zone", {"castle", "tower"})`. Goals: *Reach the end*, *Race against the clock*, *Collect things*, *Break things*,
*Break the city*, *Beat all the enemies*, *Just play*; each is an ordinary diagram (a kid can open it in the Game process window and
change it). On the last screen *Play it* is only possible when the game can be finished, and it checks again, so a game changed in the
node view meanwhile is not played broken.

```lua
kidsmenu.names("zone", { "castle", "tower" })
kidsmenu.open()
-- every frame: for each pad press, kidsmenu.input("up"|"down"|"left"|"right"|"accept"|"back"), then draw kidsmenu.view()
if kidsmenu.done() then kidsmenu.save("process.gpmn.json"); local p = process.load("process.gpmn.json"); process.start(p) end
```

The recipe `docs/cookbook/recipes/kids_goal_menu.lua` draws it as a page with `ui.open`.
