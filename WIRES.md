# Wires: connect things without writing code

A **thing** has **outputs** it fires ("onPress", "onEnter") and **inputs** it answers to ("open", "enable").
A **wire** says: *when this output fires, send that input*, optionally after a delay, optionally only once.
The wires of a scene are data, saved **in the scene file** (`editor_placed.json`, with the placed models); an older project's
`wires.json` still loads until the scene file has wires. The editor's **Wires** panel draws and edits them.
The same wires run in the game and are the same as the Lua `wire.on` / `wire.send` calls (the panel's "Show Lua").

```json
{ "wires": [ { "from": "button", "output": "onPress", "to": "door", "input": "open", "delay": 0.5, "once": true } ] }
```

## Things
- A **trigger zone with a name** is a thing: outputs `onEnter`, `onLeave`; inputs `enable`, `disable` ([ZONES.md](ZONES.md)).
- A script makes one with `wire.thing{name=, pos=, outputs={...}, inputs={open=function(arg) ... end}}`.
- `wire.fire("button", "onPress")` fires an output; `wire.send("door", "open")` skips the wires and sends directly.
- An input with no handler reaches the `Wire` hook, `e = {from, output, to, input, arg}`.

## Door wired to a button
```lua
wire.thing{name = "door", pos = Vec(0, 1, 4), inputs = {open = function() print("door open") end}}
zone.add{name = "button", shape = "sphere", pos = Vec(0, 1, 0), radius = 1, who = "player"}
```
and in `wires.json`: `button.onEnter -> door.open`. Walk into the button zone and the door opens.

## Prefabs
A prefab can carry its own wires, and every copy gets its own set. In `prefabs/<name>.prefab.json`:
```json
"wires": [ { "from": "switch", "output": "onUse", "to": "flame", "input": "toggle" } ]
```
`self` is the copy, any part's name is that part of the copy, any other name is a thing of the scene (a door elsewhere).
A copy is called `<prefab>#<id>` (`prefab.thing(inst)` tells you) and each part `<prefab>#<id>.<part>`. Lights answer
`on`, `off` and `toggle`; sounds and effects answer `on` and `off`. Edit the prefab file (or in the editor) and every copy
follows: the wires are made again for each copy. A copy that goes takes its wires with it.

## Rules
- Wires go away with the thing's script on unload; a wire to a missing thing waits (and the panel shows it red).
- `once` wires send a single time, `delay` is game seconds.

## Things made of parts are wire things
A thing with a `model` part (see [PARTS.md](PARTS.md)) answers `show`, `hide` and `toggle` (they set the part's `visible`), so a button can
wire to a crate made in the Things panel. Zone parts already answer `enable` and `disable`. The list follows the Things panel: add or rename
a thing and it appears in the Wires panel's pickers on the next frame.
