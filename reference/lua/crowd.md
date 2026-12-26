# crowd

Crowds on the navmesh - up to 1,024 agents that walk, steer and keep out of each other's way.

Crowd simulation (Detour crowd, khy/ai/Crowd.h, docs/AI.md "Crowds"). Agents walk the navmesh
to where they are sent, avoiding each other and the obstacles. Give an agent a model and its
walk and idle clips, and it is moved, turned and animated by itself; models of the same clip
share their skinning, so thousands draw cheaply. Needs nav.build first; building again removes
the crowd. 1,024 agents at most.


## crowd.add(pos, opts?) -> id, reason

Adds an agent on the navmesh (with a model to animate); returns its id, or nil and why.

walk and idle name the model's clips (models.clips). share = false gives the model its own
skinning instead of sharing poses with its copies.

- `pos` (Vec): Where it starts (on the mesh)
- `opts` (table, optional): The agent
- returns `id` (integer|nil): The agent
- returns `reason` (string|nil): Full, or off the navmesh

```lua
local npc = crowd.add(Vec(2, 0, 3), {model = citizen, walk = "Walk", idle = "Idle", speed = 1.2})
```

## crowd.arrived(id, within?) -> arrived

True when an agent is within a distance (0.5 m) of where it was sent.

Also true for an agent that was never sent anywhere.
- `id` (integer): The agent
- `within` (number, optional): Metres (default 0.5)
- returns `arrived` (boolean): It is there

## crowd.count() -> n

How many agents there are, every script's.

1,024 at most.
- returns `n` (integer): Agents

## crowd.go(id, pos) -> ok

Sends an agent somewhere on the navmesh; false when the point is off it.

It plans its own path and walks it.
- `id` (integer): The agent
- `pos` (Vec): Where to go
- returns `ok` (boolean): It is on its way

```lua
crowd.go(npc, Vec(20, 0, -4))
```

## crowd.goAll(pos) -> sent

Sends this script's agents to one place (they spread round it); returns how many went.

Agents whose target is off the mesh don't count.
- `pos` (Vec): Where to go
- returns `sent` (integer): Agents on their way

## crowd.list() -> ids

Every agent's id, every script's.

In the order they were added.
- returns `ids` (integer[]): Agent ids

## crowd.position(id) -> pos

Where an agent is now.

On the navmesh.
- `id` (integer): The agent
- returns `pos` (Vec): World position

## crowd.remove(id)

Removes an agent (its model stays where it is and animates on its own).

The model is not removed; do that with models.remove.
- `id` (integer): The agent

## crowd.steer(id, v) -> ok

Moves an agent at a velocity instead of to a point (a player-steered agent).

It still avoids the others. False if the agent can't take it.
- `id` (integer): The agent
- `v` (Vec): m/s
- returns `ok` (boolean): Taken

## crowd.stop(id)

Stops an agent where it is.

crowd.go starts it again.
- `id` (integer): The agent

## crowd.velocity(id) -> v

How fast and which way an agent moves now (m/s).

Use its length to drive a walk-run mixer.
- `id` (integer): The agent
- returns `v` (Vec): m/s
