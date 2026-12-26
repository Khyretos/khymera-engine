# cbnet

Online play of Chaos Buddies

Chaos Buddies with friends on other PCs (games/chaos_buddies/src/Online.h, scripts/online.lua): the friends' bodies, what they hold and swing, the shared base walls. A game table, not the engine.

## cbnet.endStrike(id)

Stops the swing on a friend's body.

See cbnet.strike.

- `id` (integer): The friend's player id (cbnet.remotes)

## cbnet.hold(id, model?, opts?) -> ok

Puts a model in a friend's body's hand; nil empties it.

The model is one loaded here (models.load). Holding the same model again does nothing.

- `id` (integer): The friend's player id (cbnet.remotes)
- `model` (integer, optional): A model id, or nil for empty hands
- `opts` (table, optional): How it is held
- returns `ok` (boolean): true when the body took it

## cbnet.playerId(slot?) -> id

This screen's player's id in the online game (0 offline).

Slot 0 is player 1, slot 1 the split-screen player 2.

- `slot` (integer, optional): 0 or 1
- returns `id` (integer): The player id, 0 until the host gave one

## cbnet.remotes() -> list

The friends on other PCs, with where their bodies stand here.

Each entry has id, name, pos, facing, speed, held (the item number cbnet.setHeld sent), flags, and while
their body is shown top and head (the held model's ends) and body (the model instance).

- returns `list` (table[]): {id, name, pos, facing, speed, held, flags, top, head, body} each

## cbnet.replicate(ids) -> count

The breakables that break along the host's cuts, the same order on every PC.

Calling it again replaces the list. Scripts call it as they load, host and joiner alike.

- `ids` (integer[]): Breakable ids (breakable.structure)
- returns `count` (integer): How many are shared

## cbnet.ride(id, vehicle) -> ok, why

Seats a friend's body in the vehicle they drive, or gets it out.

The vehicle is this PC's copy (vehicle.spawn id) of the one they drive; nil gets the body out beside it.
scripts/online.lua calls it on "cb.vride".

- `id` (integer): The friend's player id (cbnet.remotes)
- `vehicle` (integer|nil): This PC's vehicle id, or nil to get out
- returns `ok` (boolean): true when seated (or out)
- returns `why` (string|nil): why not, when ok is false

## cbnet.setBody(id, body) -> ok, why

Draws a friend's body as they picked it on their PC.

"male", "female", or a model from models.load with the mannequin's bones (a Human, shared.cb.humanModel).
scripts/online.lua sends each PC's pick ("cb.body") and calls this for every friend.

- `id` (integer): The friend's player id (cbnet.remotes)
- `body` (string|integer): "male", "female" or a model id
- returns `ok` (boolean): true when it is drawn so
- returns `why` (string|nil): why not, when ok is false

## cbnet.setHeld(kind, flags?, slot?)

Tells the others what this screen's player holds.

The number is the script's own (online.lua: the item's place in the menu order, 0 nothing).

- `kind` (integer): 0..255
- `flags` (integer, optional): 8 bits of the script's own
- `slot` (integer, optional): 0 player 1, 1 player 2

## cbnet.shot(name) -> asked

Saves the next frame as a PNG in KHY_NETCHECK_SHOTS' folder (the 2-PC run's pictures).

The file is <KHY_NETCHECK_SHOTS>/<name>.png; without that folder nothing is saved and it answers false. The log
says "online: picture <path>" once the file is written. scripts/zz_netcheck.lua takes the waiting screen and the
lobby with it.

- `name` (string): the file's name without .png (letters, digits, - and _)
- returns `asked` (boolean): true when the picture was asked for

## cbnet.state() -> role, online

How this PC plays and whether it is online.

"offline", "host" or "client", and true while connected (or hosting).

- returns `role` (string): "offline", "host" or "client"
- returns `online` (boolean): Connected or hosting

## cbnet.stepAside(slot?)

This screen's player was just put somewhere; steps aside if someone stands there.

A joiner calls it once it stands at its spawn: from then on the host sees it (else after 10 s).

- `slot` (integer, optional): 0 player 1, 1 player 2

## cbnet.strike(id, clips, opts?) -> ok

Plays a swing on a friend's body's arms.

The clips are the ones person.strike played on their PC (online.lua sends them).

- `id` (integer): The friend's player id
- `clips` (string[]): Clip names, or one name
- `opts` (table, optional): How it plays
- returns `ok` (boolean): true when a clip played
