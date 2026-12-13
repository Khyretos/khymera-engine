# State machines

A state machine says what something is doing right now (Patrol, Chase,
Stunned), what it does while it's doing it, and what makes it switch.
It's the tool for characters, enemies, doors, menus, game rounds and
anything else with a few clear modes.

Khymera has one state machine runtime, `khy::fsm` (`khy/StateMachine.h`), that
covers every kind games use, and runs the same from C++, Lua (`fsm.*`),
the node graph and data files:

| Kind | What it is | Example |
|---|---|---|
| Flat | states side by side | Idle, Walk, Jump |
| Hierarchical | states inside states; a transition on the parent works from every child | Combat holds Attack and Defend; "hp < 30 → Flee" is written once, on Combat |
| Pushdown | `push` goes somewhere and remembers where it was; `pop` goes back | a pause menu over gameplay, a stagger in the middle of an attack |
| Orthogonal (parallel) | a parallel state runs all its children at once | Legs (Stand/Walk/Run) and Arms (Empty/Aim/Shoot): 3 + 3 states instead of 9 |
| History | a state can come back to the child it left (shallow) or the whole branch (deep) | leave a level to the menu, come back to the same room |

"Layered" machines (logic and animation side by side) are parallel
states at the top.

## State machine, behaviour tree or utility AI?

- **State machine**: a handful of clear modes with clear reasons to
  switch. Easy to read, easy to debug (`fsm.describe`), predictable.
- **Behaviour tree** (`bt.*`, [AI.md](AI.md#behaviour-trees)): a plan with
  steps and fallbacks ("try melee, else ranged, else flee"), where listing
  every transition by hand would get out of hand.
- **Utility AI** ([AI.md](AI.md)): picking among many wants by score
  (hungry, tired, scared).

They mix: a state can run a behaviour tree while it's active, a tree leaf
can send an event to a machine.

## Lua in one minute

```lua
fsm.define("door", { states = {
  { name = "Shut", on = { open = "Open" } },
  { name = "Open", after = 3, go = "Shut",          -- closes again by itself
    enter = function(m) audio.play("creak") end } } })

local door = fsm.create("door")   -- steps by itself every frame
fsm.send(door, "open")
print(fsm.state(door))            -- "Open"
```

The whole guard (patrol, chase, search, a stun that resumes what it was
doing) is the cookbook recipe
[guard_states.lua](cookbook/recipes/guard_states.lua).

### Functions

| Call | What it does |
|---|---|
| `fsm.define(name, machine)` | Stores a machine shape under a name (a table, or JSON text) |
| `fsm.create(name or machine [, {thing=, model=, auto=true}])` → `m` | Makes and starts a machine. `thing`: whose it is (StateChanged carries it). `model`: a model instance that plays each state's `anim`. `auto = false`: you step it yourself with `fsm.update` |
| `fsm.send(m, event)` → known | Something happened. The machine changes state if a transition listens; true when the machine knows the event |
| `fsm.create("name")` with no `fsm.define` | Loads the editor's saved machine `animation/<name>.fsm.json` (project, then game folder); a later save is picked up while it runs, the machine staying in its state |
| `fsm.update(m, dt)` | Steps a machine made with `auto = false`: update functions, then timed and conditional transitions |
| `fsm.go(m, state)` | Straight to a state, from wherever it is |
| `fsm.push(m, state)` / `fsm.pop(m)` | Go somewhere and remember / go back (pop returns false when nothing was pushed) |
| `fsm.state(m)` | `"Combat.Attack"`; with parallel states `"Body.Legs.Run \| Body.Arms.Aim"` |
| `fsm.is(m, state)` | In that state? A parent counts while any of its children is active |
| `fsm.time(m [, state])` | Seconds in that state (default: the current one) |
| `fsm.set(m, key, value)` / `fsm.get(m, key)` | The machine's blackboard, which `key` conditions read |
| `fsm.condition(name, function(m) ... end)` | A named condition any machine's `when` can use |
| `fsm.save(m)` / `fsm.load(m, text)` | The machine's state as JSON text, and back (a save file, a checkpoint) |
| `fsm.spec(name or m)` | The machine's shape as JSON text (what an editor saves) |
| `fsm.describe(m)` | The tree with the active states marked and their times |
| `fsm.destroy(m)`, `fsm.exists(m)`, `fsm.count()` | |

A state's functions: `enter = function(m, state)`, `exit = function(m,
state)`, `update = function(m, dt)`. `m` is the machine, so they can call
`fsm.send(m, ...)`: a send from inside a state's function waits until that
function is done, then is handled (the machine never changes under a
function that is running).

The `StateChanged` hook runs after every step that changed state, with
`{machine, state, from, thing}`:

```lua
hook.Add("StateChanged", "log", function(e) print(e.from .. " -> " .. e.state) end)
```

## The machine as data

The same shape in Lua tables, JSON files and what the editor will save:

```json
{ "name": "guard",
  "initial": "Patrol",
  "states": [
    { "name": "Patrol", "anim": "Walk", "on": { "see": "Combat" } },
    { "name": "Combat", "history": "shallow", "initial": "Attack",
      "states": [ { "name": "Attack", "after": 1.5, "go": "Defend" },
                  { "name": "Defend" } ],
      "always": [ { "to": "Flee", "key": "hp", "op": "<", "value": 30 } ] },
    { "name": "Flee", "on": { "safe": { "to": "Patrol", "when": "noEnemyNear" } } },
    { "name": "Body", "parallel": true, "states": [ "...regions..." ] } ],
  "transitions": [ { "from": "*", "event": "pause", "push": "Paused" },
                   { "from": "Paused", "event": "resume", "pop": true } ] }
```

**A state:** `name` (unique in the machine), `states` (children), `initial`
(default: the first child), `parallel: true`, `history: "shallow"` or
`"deep"`, `on` (event → transition), `always` (transitions checked every
step), `after` + `go` (a timed transition, short form), `anim`, `fade`,
`loop`, `speed` (the animation to play on enter), `tags` (free text for
tools). In Lua also `enter`, `exit`, `update`.

**A transition:** a target name, or `{to | push | pop: true, key, op,
value, when, after, internal}`, or a list of those tried in order. `key`
alone checks the blackboard value is true; with `op` (`== != < <= > >=`)
and `value` it compares. `when` names a condition (or is a function in
Lua). `after` needs that many seconds in the state. All the parts given
must hold. In the top-level `transitions` list, `from: "*"` means from
anywhere.

Names can be paths when they repeat in spirit: `"Combat.Attack"`.
Unknown keys are errors, so a typo (`"histroy"`) is caught with where it
is: `states[2] 'Combat': unknown key 'histroy'`.

## The rules

These are the usual statechart rules (UML, xstate), so what you know from
elsewhere carries over:

1. **Enter parent first, exit child first.** Going from `Patrol` to
   `Combat.Attack` runs exit Patrol, enter Combat, enter Attack.
2. **A child beats its parent.** When Attack and Combat both listen to
   "hit", Attack's transition fires and Combat's doesn't.
3. **Parallel regions each answer.** "stop" can change Legs and Arms in
   the same step.
4. **A transition leaves only what it has to:** up to the nearest common
   parent of where it starts and where it goes. Attack → Defend leaves
   Attack, not Combat. A transition to the state itself leaves and enters
   it again, unless `internal: true`.
5. **One step at a time.** Events wait in a queue (32 deep); conditional
   and timed transitions are checked after each event and every update.
6. **No endless loops.** Two states that keep sending each other back
   stop after 8 automatic changes in one step (the count is in
   `chainLimitHits()` for the profiler).
7. **Push remembers everything** (every active state and how long it had
   been active), 16 deep; a 17th push forgets the oldest.

## Node graphs

Every documented `fsm` function is a node in the "State machines"
section: **Start a state machine**, **Send an event**, **Change state**,
**Push a state**, **Go back**, and the value nodes **Is in state** and
**Current state**. **When a state machine changes state** is an event node
(attached to a thing, it only reacts to that thing's machines). Machines
made from graphs step by themselves, so a graph never needs a "tick".

## Animation

A state's `anim` (with `fade`, `loop`, `speed`) is played when the state
is entered:

- From Lua, give `fsm.create` a `model`: the model plays the clip of that
  name.
- From C++, wire the machine to an `Animator`:
  `fsm::Hooks hooks = fsm::animationHooks(fsm::animatorTarget(animator), myHooks);`
  plays the Animator state of that name with the state's crossfade.
  `AnimationTarget` takes any "play this, fade over that" function, so the
  same works for the new animation layers as they land.

A child without an `anim` leaves its parent's playing.

### Layers (G158)

A state, usually a parallel region at the top, can name the animation layer its states play on, as Unity's Animator
layers or Unreal's layered blend per bone do:

```json
{ "name": "Body", "parallel": true, "states": [
    { "name": "Legs", "layer": 0, "states": [ { "name": "Stand", "anim": "Idle_Loop" }, { "name": "Walk", "anim": "Walk_Loop" } ] },
    { "name": "Arms", "layer": { "index": 1, "mask": ["spine_01"], "weight": 0.9, "additive": false },
      "states": [ { "name": "Empty" }, { "name": "Chop", "anim": "TreeChopping_Loop" } ] } ] }
```

- `layer` is the AnimPlayer layer (0 the base, up to 15), or an object with its `index`, the bones it moves (`mask`: these
  bones and the ones under them; empty moves every bone), its `weight` (0 to 1) and `additive` (adds its motion instead of
  replacing it). Each layer belongs to one state: naming it twice is an error.
- A state without one plays on its nearest parent's layer (`Definition::layerState`), or layer 0 when none sets one.
- A machine with any layer plays every clip through the model's `AnimPlayer` (`ModelModule::animPlayer`), each state on its
  layer with that layer's mask, weight and additive flag. A machine with none plays plain clips, as before.
- A leaf on a layer above 0 with no `anim` fades its layer out (Arms `Empty`: the legs show alone again).

### Behaviour trees in states (G158)

`"behaviour": "patrol"` on a state runs the behaviour tree `bt.define("patrol", ...)` made while the state is active
(Unreal's State Tree runs tasks in states the same way): `fsm.*` machines make the tree on entering, tick it every step with
the step's time, and free it on leaving. The tree's leaves run on the main Lua state; a leaf that fails is logged once. The
machine doesn't wait for the tree: its own transitions still decide when to leave (a tree can `fsm.send` its machine).

## C++

```cpp
#include "khy/StateMachine.h"
using namespace khy::fsm;

auto def = std::make_shared<Definition>();
StateId idle = def->add("Idle"), walk = def->add("Walk");
StateId combat = def->add("Combat");
StateId attack = def->add("Attack", combat), defend = def->add("Defend", combat);
def->on(idle, "move", walk);
def->on(combat, "lost", idle);           // from Attack or Defend
Guard hurt; hurt.key = "hp"; hurt.hasOp = true; hurt.op = khy::ai::BtOp::Less; hurt.value = 30.0;
def->when(combat, hurt, idle);
std::string error;
def->finalize(error);                    // or Definition::fromJson(json, error)

Hooks hooks;                             // one per kind of thing, shared
hooks.onEnter = [](StateMachine& m, StateId s) { /* ... */ };
StateMachine m(def, &hooks);
m.start();
m.send("move");
m.update(dt);
```

- **Many at once:** `MachineSet` keeps hundreds of machines of one
  definition (crowds, bullets, guards), steps them in one call, gives
  each a handle and an `owner` (an entity or thing id), broadcasts events
  and counts how many are in each state (`countIn(alert)`).
- **Saving:** `save()` / `load()` write JSON by state path, so a save still
  loads after states were added or removed in the editor (states that are
  gone are skipped, missing ones start from their initial child). Loading
  runs no enter/exit hooks.
- **Rollback and replays:** `capture()` / `restore()` copy the whole state
  (no hooks); the same inputs from the same snapshot give the same result,
  and nothing reads a clock or random numbers.

The engine has no ECS registry; `MachineSet` with `owner` ids is the
seam an ECS or the editor's entity list plugs into.

## Speed

Measured in a Release build (cloud CPU, 2026-11-07): 1000 guard machines,
each getting 3 events and an update every frame, cost **0.14 ms a frame**,
0.8% of the 16.7 ms a 60 fps frame has. That is about 50 ns per event, and
**no memory is allocated** while machines run (counted with a replaced
`operator new`). Making a machine allocates its arrays once.

## HFSM2: the compile-time option

For C++ whose machine never changes shape, the engine also carries
[HFSM2](https://github.com/andrew-gresyk/HFSM2) (MIT, `third_party/hfsm2`,
`#include <hfsm2/machine.hpp>`). Its states are C++ types, so the
compiler builds the machine: in the same test as above it ran at about
13 ns per event (0.04 ms a frame for the 1000 machines), roughly 4 times
faster than `khy::fsm`. The price is that nothing can build or change an
HFSM2 machine while the game runs: not Lua, not the node graph, not the
editor. That is why `khy::fsm` is the main one.

`tests/test_state_machine_hfsm2.cpp` builds the same machine (nested,
history, parallel regions) in both and checks they agree after every
event; it is also the example to copy for HFSM2. Use HFSM2 for hot C++
systems with many thousands of machines whose shape is fixed; use
`khy::fsm` for everything a designer, a script or the editor touches.

## Not there yet

- Sending machine state over the network is up to the game (`fsm.save`
  text, or replicate the events).
