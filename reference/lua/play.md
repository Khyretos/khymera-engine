# play

Play-to-make blocks - spawn people, props and doors, knock over, push, score.

The building blocks of play-to-make (docs/PLAY_TO_MAKE.md), bound wherever a game gives them a
world (the sandbox today, where the node graph runs on them). Every other game has a basic one: the score works,
play.say shows a line of text on the screen and play.sound plays the sound; it has a person (the mannequin) and a crate, a barrel and a ball to bring out, and
they can be removed, moved, pushed and listed; ragdoll, bat and door functions answer false. Things are ids; blocks are palette
ids ("person", "bat", "box", ...); sounds are bonk, wood, stone, metal, glass, rubber, dirt and
plastic. Every function here is also a node in the node graph. Things a script spawns belong to
it and go when it unloads (200 per script).


## play.addScore(points?) -> score

Adds points to the score (minus takes away); returns the new score.

Adds to the score. Whole scores stay whole numbers.
- `points` (number, optional): Points to add
- returns `score` (number): The score now

## play.all(block) -> things

Every thing of one block in the world now.

The ids of every thing of that block, e.g. play.all("ball").
- `block` (string): A block id
- returns `things` (Thing[]): Their ids

## play.blockOf(thing) -> block

Which block a thing is ("person", "crate", ...), or nil.

The block id of a thing, nil if there is no such thing.
- `thing` (Thing): The thing
- returns `block` (string|nil): Its block id

## play.blocks() -> blocks

Every block in the palette - {id, label, kind} each.

The palette, for building menus of your own.
- returns `blocks` (table[]): Each {id = string, label = string, kind = string}

## play.close(thing) -> ok

Swings a door shut (false for anything else). Needs doors.

Closes a Door block on its hinge.
- `thing` (Thing): The door
- returns `ok` (boolean): False if it isn't a door

## play.facing(thing) -> dir

The way a thing faces, flat and one metre long (times a number makes a push).

The direction a thing faces, flattened onto the ground and one metre long, or nil if there is no such thing. Times a number it is a push that way (the Launcher's shot).
- `thing` (Thing): The thing
- returns `dir` (Vec|nil): Unit vector, y = 0

```lua
play.push(ball, play.facing(launcher) * 12)
```

## play.isDown(thing) -> down

Whether a person has fallen over. Needs people.

True while a person is down (ragdolled).
- `thing` (Thing): The person
- returns `down` (boolean): Fallen over

## play.isOpen(thing) -> open

Whether a door is open (or opening). Needs doors.

True when a door is open or swinging open.
- `thing` (Thing): The door
- returns `open` (boolean): Open

## play.lookAt(thing, at?) -> ok

A person turns their head toward a thing, a place or you. Needs people.

The person keeps looking at at (a thing, a Vec place, or you when left out), on top of whatever they play, until play.lookAway.
- `thing` (Thing): The person
- `at` (Thing|Vec, optional): A thing, a place, or nothing for you
- returns `ok` (boolean): False if it can't look (not a person, or at is gone)

## play.lookAway(thing) -> ok

A person looks ahead again. Needs people.

Ends play.lookAt.
- `thing` (Thing): The person
- returns `ok` (boolean): False if not a person

## play.moveTo(thing, pos) -> ok

Puts a thing at a place at once (its bottom middle); false if it can't be moved.

Moves a thing straight there. False for a person who is down, something in pieces, or an animal (the AI walks those).
- `thing` (Thing): The thing
- `pos` (Vec): Where its bottom middle goes
- returns `ok` (boolean): False if it can't be moved

## play.open(thing) -> ok

Swings a door open (false for anything else). Needs doors.

Opens a Door block on its hinge. A door's own recipe does this when it is tapped.
- `thing` (Thing): The door
- returns `ok` (boolean): False if it isn't a door

## play.position(thing) -> pos

Where a thing is (its bottom middle), or nil.

The position of a thing's bottom middle, or nil if there is no such thing.
- `thing` (Thing): The thing
- returns `pos` (Vec|nil): Position

## play.push(thing, push?) -> ok

Pushes a thing (m/s, at most 20) - a box slides and tumbles, a person staggers.

Gives a thing a push. False for what can't move (walls, animals, props in Build mode).
- `thing` (Thing): The thing
- `push` (Vec, optional): Metres per second, at most 20
- returns `ok` (boolean): False if it can't move

## play.ragdoll(thing, push?) -> ok

Knocks a person over, pushed this way (m/s, 20 at most). Needs people.

Makes a person fall over as a ragdoll. They get up again by themselves, or with play.standUp.
- `thing` (Thing): The person
- `push` (Vec, optional): Metres per second
- returns `ok` (boolean): False if not a person

```lua
play.ragdoll(guard, Vec(0, 2, -6))
```

## play.remove(thing) -> ok

Takes a thing out of the world.

Removes a thing.
- `thing` (Thing): The thing
- returns `ok` (boolean): False if there was no such thing

## play.say(text)

Shows words on the screen for a few seconds.

Shows text on screen. Any value works (say(3) or say(true) print it).
- `text` (any): What to show

```lua
play.say("Score: " .. play.score())
```

## play.score() -> score

The score now.

The play score (whole numbers stay whole).
- returns `score` (number): Points

## play.setScore(points?)

Makes the score this number (0 starts again).

Sets the score.
- `points` (number, optional): The new score

## play.sound(name?, pos?)

Plays a sound (bonk, wood, stone, metal, ...), at a place if given.

Plays one of the play sounds - bonk, wood, stone, metal, glass, rubber, dirt or plastic.
- `name` (string, optional): The sound
- `pos` (Vec, optional): Where (left out: everywhere)

## play.spawn(block, pos, yaw?) -> thing

Brings out a new thing of a block at a place; returns its id.

Puts a new thing in the world. It belongs to the script and goes when the script (or graph) changes or unloads; 200 per script.
- `block` (string): A block id (play.blocks())
- `pos` (Vec): Where
- `yaw` (number, optional): Turn, degrees
- returns `thing` (Thing|nil): The new thing, or nil if it couldn't be made

```lua
local p = play.spawn("person", Vec(0, 0, -3), 180)
```

## play.stagger(thing, push?) -> ok

Shoves a person, who tries to keep their feet. Needs people.

A shove the person tries to stand through with their joint motors; about 4 m/s and up knocks them over and they get up by themselves (docs/PROCEDURAL_ANIMATION.md).
- `thing` (Thing): The person
- `push` (Vec, optional): Metres per second
- returns `ok` (boolean): False if not a person

## play.standUp(thing) -> ok

Stands a fallen person up again. Needs people.

Makes a person who is down get up.
- `thing` (Thing): The person
- returns `ok` (boolean): False if not a person

## play.swing(thing) -> ok

The bat swings through someone (a Hit). Needs people.

Swings the bat at a thing; the Hit hook runs for it.
- `thing` (Thing): Who to hit
- returns `ok` (boolean): False if there is no such thing
