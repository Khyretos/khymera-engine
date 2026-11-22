# Wires: connect things without writing code

A **thing** has **outputs** it fires ("onPress", "onEnter") and **inputs** it answers to ("open", "enable").
A **wire** says: *when this output fires, send that input*, optionally after a delay, optionally only once.
The wires of a scene are data in the project folder (`wires.json`); the editor's **Wires** panel draws and edits them.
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

## Rules
- Wires go away with the thing's script on unload; a wire to a missing thing waits (and the panel shows it red).
- `once` wires send a single time, `delay` is game seconds.
