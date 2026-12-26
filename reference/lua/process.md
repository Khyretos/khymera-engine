# process

Game process diagrams - the story of a game as tokens on a checked diagram.

Game processes (khy/ProcessRun.h, docs/PROCESS.md): the story of one game as a diagram (start, walk into the goal, collect two coins, win). It is checked before it runs, and its tokens move only on the game's ticks, so a save or a replay continues the same way. A zone the player enters is an Area event by itself; the rest is told with process.signal. The hooks ProcessEnter and ProcessEnd follow it. A script's processes go when it is unloaded; 64 at most.

## process.destroy(p)

Frees a diagram. A script's diagrams go when it is unloaded.

Frees a diagram. A script's diagrams go when it is unloaded.
- `p` (integer): The process

## process.exists(p) -> exists

True when a process id is loaded.

True when a process id is loaded.
- `p` (integer): The process
- returns `exists` (boolean): Loaded

## process.fact(p, name, value?) -> value

Sets (or, with no value, reads) a number that Either, Any and Loop conditions read.

Sets (or, with no value, reads) a number that Either, Any and Loop conditions read.
- `p` (integer): The process
- `name` (string): The fact
- `value` (number, optional): New value; leave out to read
- returns `value` (number|nil): The fact, when reading

## process.fail(p, on)

The player failed (die, timeout, error): a Recover edge is taken, else the game is lost.

The player failed (die, timeout, error): a Recover edge is taken, else the game is lost.
- `p` (integer): The process
- `on` (string): "die", "timeout" or "error"

## process.load(file) -> p, reason

Loads a process diagram from a JSON file in the game's folder; id, or nil and why.

A diagram with an error (no way to the end, a step missing a setting) is refused with its first message. 64 at most. See docs/PROCESS.md.
- `file` (string): "process.gpmn.json"
- returns `p` (integer|nil): The process
- returns `reason` (string|nil): Can't open it, not JSON, or what is wrong with the diagram

## process.needsDone(p, node)

Tells a diagram that a Needs group's goal was reached.

Tells a diagram that a Needs group's goal was reached.
- `p` (integer): The process
- `node` (string): The Needs node's id

## process.onStep(p, fn)

Sets what Do, Generate, Camera, Rule and Table steps do in this game.

The function gets (kind, settings) and returns true to go on, or false and why to fail the step.
- `p` (integer): The process
- `fn` (function): function(kind, settings) return true end

## process.outcome(p) -> outcome

"" while a diagram runs, then "win" or "lose".

"" while a diagram runs, then "win" or "lose".
- `p` (integer): The process
- returns `outcome` (string): The result

## process.restore(p, text) -> ok, reason

Puts a saved state back; false and why when it doesn't fit the diagram.

Puts a saved state back; false and why when it doesn't fit the diagram.
- `p` (integer): The process
- `text` (string): What process.save gave
- returns `ok` (boolean): Restored
- returns `reason` (string|nil): Why not

## process.running(p) -> running

True while a diagram runs (started, not yet won or lost).

True while a diagram runs (started, not yet won or lost).
- `p` (integer): The process
- returns `running` (boolean): Running

## process.save(p) -> text

The diagram's state as text, to keep in a save slot.

The diagram's state as text, to keep in a save slot.
- `p` (integer): The process
- returns `text` (string): The state

## process.signal(p, kind, key, amount?, total?)

Tells a diagram something happened: collect, defeat, destroy or message.

Area and Timer events need no call. For a Destroy goal in percent, pass the size of the set as total.
- `p` (integer): The process
- `kind` (string): "collect", "defeat", "destroy" or "message"
- `key` (string): The item, group, set or message name
- `amount` (number, optional): How many (default 1)
- `total` (number, optional): Size of the set, for a percent goal

## process.start(p) -> ok

Puts the first token on the diagram's Start; false when it has none or runs already.

Puts the first token on the diagram's Start; false when it has none or runs already.
- `p` (integer): The process
- returns `ok` (boolean): Started

## process.tokens(p) -> nodes

The ids of the nodes the tokens wait on.

The ids of the nodes the tokens wait on.
- `p` (integer): The process
- returns `nodes` (string[]): Node ids
