# online

Online play of the dungeon demo

Host and joiner helpers of the dungeon demo: remote players, held items, shared world options. A demo table, not the engine.

## online.adopt(options, force?) -> reloading

On a joiner: builds the host's world; true when the scripts load again to do it.

Compares the host's world options with the ones this screen built from. If they differ (or force is set on the first adopt) the scripts reload to build the host's dungeon. Gives false on a host or offline.

- `options` (table): The world options of this script (strings, numbers, booleans)
- `force` (boolean, optional): Reload on the first adopt even when the options match
- returns `reloading` (boolean): true when the scripts load again

## online.bot(slot, opts?)

Host: shows one of its own characters to the others as a network player; nil removes it.

The others draw it from online.remotes (character "dungeon.bot"). Only works while hosting.

- `slot` (integer): A bot slot (2 and up)
- `opts` (table, optional): {pos, facing, state, flags, speed, health, name}; nil removes the bot

## online.endStrike(id)

Stops the strike clip playing on a friend's body.

See online.strike.

- `id` (integer): The remote player id

## online.hold(id, model, opts?) -> ok

Puts a model in a friend's hands; nil puts it away.

Gives false when there is no body for that player yet.

- `id` (integer): The remote player id
- `model` (integer): A model id; nil puts it away
- `opts` (table, optional): {grip = 0.25, radius = 0.02}
- returns `ok` (boolean): true when the body took it

## online.onHeld(fn)

Calls fn(id, top, head, raise) after a friend's body placed its item.

For effects that must follow the held item without lag.

- `fn` (function): fn(id, top, head, raise); nil to stop

## online.option(name) -> has, value

A world option of the host this screen joined.

Gives false when this screen has not joined a host's world; otherwise true and the value (nil when unset).

- `name` (string): The option name
- returns `has` (boolean): true once joined
- returns `value` (string): The value the host set, or nil

## online.playerId(slot?) -> id

This screen's network id for local player 1 or 2.

0 while not connected.

- `slot` (integer, optional): 0 for player 1, 1 for player 2
- returns `id` (integer): The id

## online.remotes() -> players

Every other player (and the host's bots) with where this screen draws them.

One entry per remote player each call.

- returns `players` (table): A list of {id, name, character, pos, facing, netPos, yaw, speed, state, held, flags, health, top, head, body}

## online.replicateCrates(ids) -> n

Makes the level's breakable boxes break along the host's cuts.

Tells the network layer which breakable ids to keep in step between host and joiners.

- `ids` (table): A list of breakable ids
- returns `n` (integer): How many were registered

## online.setHeld(kind, flags?, slot?)

Tells the others what this screen's player holds, and its flags.

Sent with the player's state.

- `kind` (integer): What is held (0 to 255; 0 nothing)
- `flags` (integer, optional): Bits of flags (0 to 255)
- `slot` (integer, optional): 0 for player 1, 1 for player 2

## online.setWorld(options)

Host: the options this dungeon was built with.

Joiners compare these with their own in online.adopt.

- `options` (table): World options (strings, numbers, booleans)

## online.state() -> role, connected

Offline, host or client, and whether a connection is up.

A host counts as connected.

- returns `role` (string): "offline", "host" or "client"
- returns `connected` (boolean): Connected

## online.stepAside(slot?)

Steps a just-placed player clear of anyone standing there.

A joiner calls it once placed; the host may then see it.

- `slot` (integer, optional): 0 for player 1, 1 for player 2

## online.strike(id, clips, opts?) -> ok

Plays an arm clip on a friend's body, for a swing seen by the others.

Plays the first of the clip names it finds. rate must be above 0 and hitAt 0 or more.

- `id` (integer): The remote player id
- `clips` (table): A list of clip names
- `opts` (table, optional): {rate = 1, mirror = false, hitAt = 0}: speed, flip left and right, time of the impact (s)
- returns `ok` (boolean): true when a clip played
