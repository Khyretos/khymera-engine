# wire

Wires - an output of one thing (a button, a zone) drives an input of another (a door), set up in the editor or in Lua.

Wires (khy/Wires.h, docs/WIRES.md). A thing has outputs it fires ("onPress") and inputs it answers to ("open").
A wire says "when this output fires, send that input", with an optional delay and a once flag. The wires of a
scene live in the project's wires.json (the editor's Wires panel edits it); from Lua you make things and listen.
A trigger zone with a name is a thing already: outputs onEnter and onLeave, inputs enable and disable.


## wire.fire(thing, output, arg?) -> n

Says that a thing's output happened; the wires from it send their inputs.

Fires the output; every wire from it is sent now or after its delay, and wire.on listeners run. Returns how many it reached.
- `thing` (string): The thing
- `output` (string): Its output
- `arg` (string, optional): Handed to the input
- returns `n` (integer): Wires and listeners reached

## wire.list() -> wires

The scene's wires (wires.json) with how often each sent.

Each entry has from, output, to, input, arg, delay, once and sent.
- returns `wires` (table): A list of wires

## wire.on(thing, output, fn, opts?)

Runs a function when a thing's output fires.

A listener on an output, besides the wires. once = true runs it a single time.
- `thing` (string): The thing
- `output` (string): Its output
- `fn` (function): function(arg)
- `opts` (table, optional): {once = true}

## wire.send(thing, input, arg?) -> taken

Sends an input to a thing right now, with no wire.

Runs the thing's handler for that input. False when nothing took it.
- `thing` (string): The thing
- `input` (string): Its input
- `arg` (string, optional): Handed to it
- returns `taken` (boolean): Whether something answered

## wire.thing(opts)

Makes something you can wire up, with its outputs and what it does for each input.

Registers a thing by name. outputs lists what it fires (wire.fire); inputs maps an input name to the function that runs when a wire (or wire.send) delivers it. An input no thing handles reaches the Wire hook. The same name again replaces the thing; it goes when its script unloads.
- `opts` (table): The thing

```lua
wire.thing{name = "door", pos = Vec(0, 1, 2), inputs = {open = function() print("open") end}}
```

## wire.things() -> names

The names of every thing that can be wired.

Scripts' things and named zones.
- returns `names` (table): A list of names
