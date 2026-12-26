# carry

What the hands hold in Kreative Destruction

Pick up, carry, throw and weigh the loose pieces broken things leave behind. A game table of the Kreative Destruction game, not the engine.

## carry.aim(from, dir, max?) -> piece, point

The loose piece the ray from `from` along `dir` hits within max metres, or nil.

Casts a ray (broken pieces included) and describes the loose piece it hits, for a pick-up prompt. The piece you hold is ignored.

- `from` (Vec): Where the ray starts (the eye)
- `dir` (Vec): Direction; need not be normalised
- `max` (number, optional): Metres
- returns `piece` (table): A piece: {body, object, mass (kg, as the physics has it: at least 0.1), solid (kg its stuff weighs), material, size (Vec, m, the world box round it), sides (Vec, m, its own sides however it lies), pos (Vec, centre of mass)}; nil when nothing pickable is hit
- returns `point` (Vec): Where the ray met the piece (world, m)

## carry.drop()

Lets go of the held piece where it is.

The held piece stays dynamic and falls. Does nothing when nothing is held.


## carry.grip(kind?, side?) -> kind, side, auto

How the piece is held (auto, front, top, under, back, next) and on which side.

Kees 2026-12-01: "4 grip types, front, top, underhand, back ... and if a player doesn't like the grip they change
it". front: in both arms in front (a flat piece too wide for its sides lies flush on level forearms and palms); top:
over the head on the raised palms; under: on edge under the right arm along the body (side -1: the left arm); back:
bent forward, on the upper back. auto: the body tries each as it stands and keeps the one that clips least (the
shared PlayerBody's chooseCarryGrip, logged as "carry grip: front .. mm, top .. mm, ..."); next: the one after the
grip now. side -1 / 1 moves a top or back piece along its length (carry.tune gripSide). The hands take it again when
it changes. Resets to auto, side 0 when nothing is carried. KD's carry.lua binds X, B, Y, LB and RB to change it.

- `kind` (string, optional): auto, front, top, under, back or next; nil only asks
- `side` (integer, optional): -1 left, 0 the middle, 1 right (kept when left out)
- returns `kind` (string): the grip now (on auto, the one the body chose)
- returns `side` (integer): its side now
- returns `auto` (boolean): true when the body chose it

## carry.hands(n?) -> n

Hold the piece in one hand at the side (1) or both arms in front (2); returns which.

Kees 2026-11-30: "one slot if it is under about 20 kg and hand-sized, or long but light; two for bigger or heavier
pieces". In one hand the piece stands on edge beside the right leg, the palm on its top edge like a briefcase's
handle; the left arm swings free. KD's carry.lua chooses as it picks a piece up (B.carry.grab). The hands take it
again when it changes. Resets to 2 when nothing is carried.

- `n` (integer, optional): 1 or 2
- returns `n` (integer): the hands it is carried in now

## carry.held() -> piece

The piece in the hands, or nil.

Describes the piece picked up with carry.pickUp, or gives nothing when the hands are empty.

- returns `piece` (table): A piece: {body, object, mass (kg, as the physics has it: at least 0.1), solid (kg its stuff weighs), material, size (Vec, m, the world box round it), sides (Vec, m, its own sides however it lies), pos (Vec, centre of mass)}; nil when empty

## carry.inside(min, max) -> pieces

The loose pieces whose centre is inside a box.

Lists the loose pieces (not the held one) whose centre of mass lies between min and max. Use it for goal zones and scoring.

- `min` (Vec): Low corner of the box
- `max` (Vec): High corner of the box
- returns `pieces` (table): A list of pieces, each piece: {body, object, mass (kg, as the physics has it: at least 0.1), solid (kg its stuff weighs), material, size (Vec, m, the world box round it), sides (Vec, m, its own sides however it lies), pos (Vec, centre of mass)}

## carry.lift(m)

Raises the held piece above the chest by m metres, 0 to 1 (0 puts it back).

The piece is held at the chest (about 1.15 m); a skip or a cart with a high side needs it higher to get over the rim
(Kreative Destruction's skip.lua lifts it 0.6 m while the player is within 1.5 m of the skip). It stays until the next call.

- `m` (number): Metres above the usual carry height, kept between 0 and 1

## carry.materialAt(body, point) -> material

The material of the breakable piece nearest a point in a body (standing parts too).

What a hammer hit: finds the chunk of the body's breakable closest to point and gives its material name. Gives nothing when the body is not part of a breakable.

- `body` (integer): A physics body id
- `point` (Vec): Where it was hit
- returns `material` (string): The material name (stone, wood, glass ...); nil when not a breakable

## carry.materialOf(body) -> material

The material of a loose piece, or nil.

Gives the material name of a loose piece's body. Gives nothing when the body is not a loose piece.

- `body` (integer): A physics body id
- returns `material` (string): The material name; nil when not a loose piece

## carry.pickUp(body) -> ok

Picks up a loose piece; it wakes up if it was lying still.

Holds the piece (one at a time). A piece lying still moves again. Returns false when the body is not a loose piece.

- `body` (integer): A physics body id (carry.aim gives it)
- returns `ok` (boolean): true when it was picked up

## carry.piece(body) -> piece

A loose piece described as carry.held does, without picking it up.

The same table carry.held gives, for any loose piece's body: where it lies, its size and mass, so a script can
walk the player up to it before carry.pickUp (KD carry.lua: up to its side, then bend down to it).

- `body` (Handle): The piece's body (a hit's body, breakable.release's bodies)
- returns `piece` (table): A piece: {body, object, mass (kg, as the physics has it: at least 0.1), solid (kg its stuff weighs), material, size (Vec, m, the world box round it), sides (Vec, m, its own sides however it lies), pos (Vec, centre of mass)}; nil when it is not a loose piece

## carry.place(pos) -> ok

Lets go of the held piece with its middle put straight at a spot, still.

Kees 2026-12-01 (place: "a green transparent example of where the piece will be placed"). The piece keeps the way
it is held and falls and settles from there; KD's carry.lua puts the spot half the piece's height over what is under
where you look. False when nothing is held.

- `pos` (Vec): where its middle (centre of mass) goes
- returns `ok` (boolean): true when it was put there

## carry.pull(body, velocity) -> ok

Sets the velocity of a loose piece (the vacuum drawing it in).

False for anything that is not a loose breakable piece, or the piece in the hands.

- `body` (integer): the piece
- `velocity` (Vec): m/s
- returns `ok` (boolean): it was set

## carry.take(body) -> mass, material

Removes a loose piece from the world and gives its mass and material.

Takes the piece out of its breakable (a pick-up that keeps the wood or stone in your pocket). Drops it from your hands first when held. Gives nothing when the body is not a loose piece.

- `body` (integer): A physics body id
- returns `mass` (number): Mass in kg
- returns `material` (string): The material name

## carry.throw(speed?, velocity?)

Lets go of the held piece, thrown along the player's facing and a little up.

Sets the piece's velocity to speed m/s along the way the player faces, tilted up a little, then lets go. With
`velocity` the piece flies exactly that (at most 25 m/s): carry.lua's planned arc, steered into the skip by its
assist. Does nothing when nothing is held.

- `speed` (number, optional): m/s
- `velocity` (Vec, optional): m/s, the exact throw (overrides speed)

## carry.tune(opts?) -> values

Sets how a carried piece is held (fields left out stay) and returns the current values.

The hold (Kees 2026-11-30: "keep it static in front, like the sledgehammer"): ahead (m in front of the chest),
chestUp (m over the feet), chestFollow (0..1, how much of the chest's bob it goes with), underUp (m: a flat piece held from under sits this much higher, the forearms below it), guard (N·s: a held piece's bumps lighter than this break neither it nor what it hits; a hard hit still splits it and the hands keep the biggest part), oneSide / oneHandY / oneAhead (m: where a piece in one hand hangs), holdStiff (1/s, how fast it settles on its place; higher = stiffer), turnRate (1/s,
how fast it turns with you) and caughtAt (m pushed off the hands before it drops). KD sets them from
B.carry.hold in 00_balance.lua.

- `opts` (table, optional): {ahead, chestUp, chestFollow, guard, underUp, oneSide, oneHandY, oneAhead, holdStiff, turnRate, caughtAt}
- returns `values` (table): the values now in use

## carry.turn(along?) -> along

Turns the carried piece end first or back across the body; returns which way it is now.

Kees 2026-11-30: "big planks should be thrown in a specific way, a little puzzling and skill involved": a long plank
carried end first flies end first, into a skip it would not fit across. Without an argument it turns to the other
way; the hands take it again where it is. KD binds it to R (carry.turn).

- `along` (boolean, optional): true = end first along the facing, false = across the body
- returns `along` (boolean): the way it is carried now
