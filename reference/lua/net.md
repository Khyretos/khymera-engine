# net

Multiplayer - messages, calls the server answers, synced tables, groups (rooms).

Networking for scripts (docs/NETWORKING.md, docs/SCRIPTING.md "Online"). Scripts whose file
starts with sv_ run where the game's truth is kept (the host, or khy_server); the others run on
every player's machine. net.send passes messages (the NetMessage hook gets them), net.call asks
the server and gets exactly one answer later, synced tables share state everyone watches, and
groups split one server into rooms. Messages are plain values, about 400 bytes encoded. The
same code works offline: the sv_ scripts then run on this machine.


## net.call(name, data, fn?) -> sent

Asks the server something; the callback gets exactly one answer later (ok, answer).

ok is true with what the handler returned, or false with why: its own reason, no handler,
the handler failed, the server is busy, no answer in 10 s, or the connection went. Returns
false and never answers when it can't be sent. 64 calls can wait at once.

- `name` (string): The handler's name
- `data` (any): Plain values
- `fn` (function, optional): fn(ok, answer)
- returns `sent` (boolean): It was sent

```lua
net.call("join_court", {court = 3}, function(ok, answer)
  if ok then print("my seat:", answer.seat) else print("no:", answer) end
end)
```

## net.connected() -> connected

True while connected to a game (or, on a server, while it runs).

Offline it is false.
- returns `connected` (boolean): Online

## net.drawTime() -> seconds

The moment on the shared clock that other players are drawn at.

net.time() less the interpolation delay. A hit on another player's body is claimed at this time (combat.skinJudge), because that is the pose this screen showed.
- returns `seconds` (number): Seconds on the shared clock

## net.group(player) -> group

The group a player is in (0 by default).

Readable everywhere.
- `player` (integer): The player
- returns `group` (integer): 0..65535

## net.handle(name, fn)

Answers net.call by name (in an sv_ script); nil removes the handler.

fn(data, from) returns the answer, or nil and why. When it refuses or fails, what it sent,
saved and changed in synced tables is undone (on khy_server also spawns, kicks and scores).
One handler per name.

- `name` (string): The call's name
- `fn` (function|nil): fn(data, from) -> answer, or nil and why

```lua
net.handle("join_court", function(data, from) return {seat = 1} end)
```

## net.isServer() -> yes

True where the game's truth is kept (offline, host or server).

Only there can synced tables change.
- returns `yes` (boolean): This machine decides

## net.playerId() -> id

This machine's player id (1..255; 0 on a dedicated server).

The id the other players' net.players() lists for you.
- returns `id` (integer): The player id

## net.players() -> list

The other players, {id, name} each (on a server also pos).

Not including this machine's player.
- returns `list` (table[]): {id, name, pos} each

## net.role() -> role

How this machine plays - "offline", "host", "client" or "server".

"server" in a dedicated khy_server.
- returns `role` (string): "offline", "host", "client" or "server"

## net.send(name, data, player?) -> sent

Sends a named message - client to host, host or server to every player (or one).

The receiver's scripts get the NetMessage hook (name, data, from). The name is 1..64
characters; data is plain values (no functions). Returns false when not connected. Inside a
net.handle that fails, its sends are not sent. On a server a third argument sends to one
player.

- `name` (string): The message's name
- `data` (any): Plain values: numbers, text, booleans, Vec, tables of them
- `player` (integer, optional): Server only: to this player
- returns `sent` (boolean): It was sent

```lua
net.send("court", {court = 3, players = {"Kees", "Ann"}})
```

## net.setGroup(player, group)

Puts a player in a group (a room, a court); host or server only.

A player is sent the players and bodies of their group and the ones they show. 0 is the default group.
- `player` (integer): The player
- `group` (integer): 0..65535

## net.setState(s)

This machine's player as the others see it - where, how fast, which way, what doing.

Sent every network tick (NetModule::setLocalPlayer) and slid between ticks on the other machines, where
net.states() reads it. Fields left out keep their value. Nearby voice chat comes from pos (plus the mouth
height), so set it where your player is, even on a surfboard. state and flags are the game's own (a surfer:
paddling, riding, wiped out); teleported says the next jump in pos is real (a respawn), not to be slid.

- `s` (table): The state

```lua
net.setState{pos = s.position, velocity = s.velocity, yaw = s.heading, state = 2, speed = s.speed}
```

## net.showGroups(player, groups?)

Lets a player also see other groups (a spectator watching court 3); host or server only.

A list of up to 64 groups; nil shows only their own.
- `player` (integer): The player
- `groups` (integer[], optional): Groups to see

## net.solid(player, solid)

Whether a player has a body in the server's physics (spectators walk through the ball).

Host or server only.
- `player` (integer): The player
- `solid` (boolean): true: collides

## net.states() -> list

The other players' states (net.setState on their machines), slid between ticks for now.

A player the server hides from you (groups, fog of war) is left out. Not including this machine's player.
- returns `list` (table[]): {id, name, pos, velocity, yaw, state, flags, speed, progress, aux} each

```lua
for _, p in ipairs(net.states()) do drawSurfer(p.id, p.pos, p.yaw, p.state) end
```

## net.table(name) -> tbl

A synced table everyone can watch (sv_ scripts only); rows with :set, :get, :remove.

Keys are whole numbers or text, a row is plain values. Watchers get the rows once, then only
the changes, once a frame. Only where the sv_ scripts run can it change.

- `name` (string): The table's name
- returns `tbl` (table): The synced table

```lua
local courts = net.table("courts")
courts:set(3, {court = 3, score = "0-0"})
```

## net.time() -> t

Seconds on the session's shared clock - the same for every player at the same moment.

The host's own session time; a client's estimate of it from the snapshots (a few ms off); offline the
game's own time. Anything computed from this number alone (surf waves, surf.height) looks the same on
every machine without being sent.

- returns `t` (number): Seconds

```lua
local t = net.time()
```

## net.watch(name, filter?, fn?) -> view

Watches a synced table's rows (with a filter); the callback gets each change.

fn(event, key, row, old) with event "insert", "update", "delete", "ready" (the first rows
are in) or "error". A filter {court = 3} keeps the rows whose fields are equal. The view's
:rows() and :get(key) read its copy.

- `name` (string): The table's name
- `filter` (table, optional): {field = value}
- `fn` (function, optional): fn(event, key, row, old)
- returns `view` (table): The view
