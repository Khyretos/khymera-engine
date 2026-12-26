# coop

The second player of the dungeon demo

Local two-player helpers of the dungeon demo: the partner's position, hands and buttons. A demo table, not the engine.

## coop.facing() -> dir

The way the second player faces, or nil before they join.

A direction vector of the partner's character.

- returns `dir` (Vec): Facing direction

## coop.held() -> top, head

The top and head of what the partner holds; nil when empty.

For effects on a held tool (a torch flame, a hammer head). Gives nothing when the partner has not joined or holds nothing.

- returns `top` (Vec): Top of the held item
- returns `head` (Vec): Middle of its head

## coop.hold(model, opts?) -> ok

Puts a model in the partner's hands; nil puts it away.

The partner is the second local player. Gives false when they have not joined.

- `model` (integer): A model id (models.load); nil puts it away
- `opts` (table, optional): {grip = 0.25, radius = 0.02}: how far down the handle the hand is (m), and the handle radius
- returns `ok` (boolean): true when it was done

## coop.onHeld(fn)

Calls fn(top, head, raise) each frame the partner holds something.

Runs right after the partner's body placed the item, like player.onHeld, so a placed light or effect does not lag.

- `fn` (function): fn(top, head, raise): item top and head (Vec) and how far it is raised (number); nil to stop

## coop.players() -> n

1, or 2 once someone joined the second seat.

Count of local players now playing.

- returns `n` (integer): 1 or 2

## coop.position() -> pos

The second player's feet, or nil before they join.

Where the partner's character stands.

- returns `pos` (Vec): Feet position

## coop.pressed(action) -> pressed

Did the second player press an action this frame (their own controller only).

False while they have not joined.

- `action` (string): An input action name
- returns `pressed` (boolean): true on the frame it went down

## coop.teleport(pos)

Puts the second player somewhere.

Does nothing before they join.

- `pos` (Vec): Where their feet go
