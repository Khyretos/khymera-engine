# bt

Behaviour trees - sequences, selectors, decorators and leaves that tick once a frame.

Behaviour trees (khy/ai/BehaviorTree.h, docs/AI.md "Behaviour trees"): scripted behaviour
with steps and fallbacks ("try melee, else ranged, else flee"). A tree is a nested table
whose first item is the node type: composites (sequence, selector, reactive_sequence,
reactive_selector, parallel, random_selector, random_sequence), decorators (inverter,
succeeder, failer, repeat, retry, until_fail, cooldown, timeout, delay) and leaves (action,
condition, check, set, wait, chance, success, failure, subtree). Every node answers
"success", "failure" or "running"; nodes share a blackboard. 512 trees at most.


## bt.count() -> n

How many trees exist now, every script's.

512 at most.
- returns `n` (integer): Trees

## bt.create(tree, opts?) -> tree

Makes a behaviour tree from nested tables; returns its id.

Actions are function(bb, dt) returning "success", "failure" or "running"; conditions are
function(bb) returning true or false. seed makes random nodes repeatable.

- `tree` (table): {"selector", child, child, ...}
- `opts` (table, optional): Options
- returns `tree` (integer): The tree

```lua
local guard = bt.create({"selector",
  {"sequence", {"check", "seesPlayer"}, {"action", function(bb, dt) return "running" end}},
  {"wait", 2}})
```

## bt.define(name, tree)

Names a tree other trees use as "name" or {"subtree", "name"}.

For parts many trees share (a "flee" branch).
- `name` (string): The tree's name
- `tree` (table): Nested node tables

## bt.describe(tree) -> text

The tree as readable text, each node with its last answer (for debugging).

Print it, or show it in a debug panel.
- `tree` (integer): The tree
- returns `text` (string): Lines of text

## bt.destroy(tree)

Removes a tree.

Not while it is ticking.
- `tree` (integer): The tree

## bt.exists(tree) -> exists

True when the id is a tree that still exists.

False after bt.destroy or when its script reloaded.
- `tree` (integer): The tree
- returns `exists` (boolean): It exists

## bt.get(tree, key) -> value

A value from a tree's blackboard, or nil.

As bt.set or a set node stored it.
- `tree` (integer): The tree
- `key` (string): The value's name
- returns `value` (any): The value, or nil

## bt.reset(tree)

Starts a tree over; running nodes get their abort callback.

Not while the tree is ticking.
- `tree` (integer): The tree

## bt.set(tree, key, value)

Stores a value on a tree's blackboard (nil removes it).

check nodes and the tree's functions read it.
- `tree` (integer): The tree
- `key` (string): The value's name
- `value` (number|boolean|string|Vec|nil): The value, or nil

```lua
bt.set(guard, "seesPlayer", true)
```

## bt.status(tree) -> status

What the tree answered on its last tick ("success", "failure", "running").

Without ticking it again.
- `tree` (integer): The tree
- returns `status` (string): Its last answer

## bt.tick(tree, dt) -> status

Runs a tree for one frame; returns "success", "failure" or "running".

A running node is ticked again next frame where it left off. Not from inside the tree's own leaves.
- `tree` (integer): The tree
- `dt` (number): Seconds this frame
- returns `status` (string): "success", "failure" or "running"

```lua
hook.Add("Think", "guard", function(dt) bt.tick(guard, dt) end)
```
