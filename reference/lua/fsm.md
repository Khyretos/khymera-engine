# fsm

State machines - flat, nested, pushdown, parallel and history states, from Lua or data.

State machines (khy/StateMachine.h, docs/STATE_MACHINES.md). A machine says what something is
doing now (Patrol, Chase, Stunned), what it does meanwhile, and what makes it switch. States
can hold states (a transition on Combat works from every child), push and pop (a pause menu),
run in parallel (Legs and Arms) and remember where they were (history). A machine shape is a
table or JSON text: {states = {{name, on = {event = target}, always, after, go, enter, exit,
update, states, parallel, history, anim}}, transitions}. The StateChanged hook follows every
change. 4,096 machines at most.


## fsm.condition(name, fn)

Names a check any machine's "when" can use (function(m) returning true or false).

For conditions written in data files, where a function can't be.
- `name` (string): The condition's name: "lowHealth"
- `fn` (function): fn(m) -> boolean

```lua
fsm.condition("lowHealth", function(m) return (fsm.get(m, "hp") or 0) < 30 end)
```

## fsm.count() -> n

How many machines exist now, every script's.

4,096 at most.
- returns `n` (integer): Machines

## fsm.create(machine, opts?) -> m

Makes and starts a machine, from a defined name or a shape; returns its id.

A name no script defined is looked up as a saved machine: animation/<name>.fsm.json in the project or game
folder (the editor's State Machine panel saves these). When that file is saved again while the game runs, its
machines go on with the new one, in the same state when it still has it.
thing: whose it is (StateChanged carries it). model: a model instance that plays each
state's `anim`. auto = false: you step it with fsm.update; otherwise it steps every frame.

- `machine` (string|table): A name from fsm.define, a shape, or JSON text
- `opts` (table|integer, optional): The options, or just the thing
- returns `m` (integer): The machine

```lua
local door = fsm.create("door")
```

## fsm.define(name, machine)

Stores a machine shape under a name, for fsm.create (a table or JSON text).

Defining a name again replaces it for machines made afterwards.
- `name` (string): The shape's name: "door"
- `machine` (table|string): {states = {...}, transitions = {...}}, or JSON text

```lua
fsm.define("door", {states = {
  {name = "Shut", on = {open = "Open"}},
  {name = "Open", after = 3, go = "Shut"}}})
```

## fsm.describe(m) -> text

The machine as readable text (states, where it is, timers) for debugging.

Print it, or show it in a debug panel.
- `m` (integer): The machine
- returns `text` (string): Lines of text

## fsm.destroy(m)

Removes a machine (its exit functions don't run).

Not from inside the machine's own functions.
- `m` (integer): The machine

## fsm.exists(m) -> exists

True when the id is a machine that still exists.

False after fsm.destroy or when its script reloaded.
- `m` (integer): The machine
- returns `exists` (boolean): It exists

## fsm.get(m, key) -> value

A value from the machine's blackboard, or nil.

As fsm.set stored it.
- `m` (integer): The machine
- `key` (string): The value's name
- returns `value` (any): The value, or nil

## fsm.go(m, state)

Puts a machine in a state now, from wherever it is.

Exit and enter functions run as for any change.
- `m` (integer): The machine
- `state` (string): A state's name or path: "Combat.Attack"

## fsm.is(m, state) -> yes

True when the machine is in a state (a parent counts while any child is).

fsm.is(m, "Combat") is true in Combat.Attack.
- `m` (integer): The machine
- `state` (string): A state's name or path
- returns `yes` (boolean): It is in it

## fsm.load(m, text) -> ok, reason

Puts back what fsm.save gave; true, or false and why.

Not from inside the machine's own functions.
- `m` (integer): A machine of the same shape
- `text` (string): From fsm.save
- returns `ok` (boolean): It was loaded
- returns `reason` (string|nil): What is wrong with it

## fsm.pop(m) -> done

Goes back to where the machine was before the last fsm.push; false if none.

The state it returns to resumes where it was.
- `m` (integer): The machine
- returns `done` (boolean): It went back

## fsm.push(m, state)

Goes to a state and remembers where it was, for fsm.pop (a pause menu, a stagger).

Pushes nest; each pop goes back one.
- `m` (integer): The machine
- `state` (string): A state's name or path

## fsm.save(m) -> text

The machine's state and blackboard as JSON text, for a save game.

fsm.load puts it back.
- `m` (integer): The machine
- returns `text` (string): JSON

## fsm.send(m, event) -> known

Tells a machine something happened ("open", "hit"); true when it knows the event.

It changes state if a transition from where it is listens for the event.
- `m` (integer): The machine
- `event` (string): The event
- returns `known` (boolean): Some transition listens for it

```lua
fsm.send(door, "open")
```

## fsm.set(m, key, value)

Stores a value on the machine's blackboard (nil removes it).

Conditions and state functions read it with fsm.get. Saved with fsm.save.
- `m` (integer): The machine
- `key` (string): The value's name
- `value` (number|boolean|string|Vec|nil): The value, or nil

```lua
fsm.set(guard, "hp", 80)
```

## fsm.spec(machine) -> text

A machine's shape as JSON text (what the editor saves), from its name or a machine.

Functions show as their "lua#N" names.
- `machine` (string|integer): A defined name or a machine
- returns `text` (string): JSON

## fsm.state(m) -> path

Where the machine is, "Combat.Attack" ("Legs.Run | Arms.Aim" with parallel states).

The full path of every active leaf state.
- `m` (integer): The machine
- returns `path` (string): The active path

## fsm.time(m, state?) -> seconds

Seconds the machine has been in a state (default the deepest active one).

Resets each time the state is entered.
- `m` (integer): The machine
- `state` (string, optional): A state's name or path
- returns `seconds` (number): Time in it

## fsm.update(m, dt)

Steps a machine made with auto = false (update functions, timed and checked transitions).

Machines that step by themselves don't need it.
- `m` (integer): The machine
- `dt` (number): Seconds, 0 or more
