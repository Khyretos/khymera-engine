# ai

Creature minds - senses, needs, moods and actions; orders; learning from examples.

Creature AI (khy/ai/AiWorld.h, docs/AI.md). A mind sees, hears and smells, gets hungry,
thirsty and tired, has a character (boldness, curiosity, aggression, sociability) and picks
its own action by utility. Orders (goTo, follow, attack...) override that until ai.free. A
species can learn from examples a player shows it. The hooks Spotted, LostSight, Heard,
Scared, Calmed, Attacks, Arrived, StartsDoing, Crosses and Lands follow it.


## ai.actor(id, pos, species?, velocity?)

Something minds see but don't steer (the player, a car); call it every frame.

Use ids from 1,000,000 up, clear of model ids. The species (default "farmer") decides how others feel about it.
- `id` (integer): 1000000 and up
- `pos` (Vec): Where it is
- `species` (string, optional): Its species
- `velocity` (Vec, optional): How it moves (m/s)

```lua
ai.actor(1000001, playerPos, "farmer", playerVel)
```

## ai.add(thing, species?) -> ok

Gives a thing a mind as a species - it sees, hears, gets hungry and decides itself.

Adding it again changes its species. False when the thing has no place in the world or the species is unknown.
- `thing` (Thing): A model a script spawned
- `species` (string, optional): A species id (ai.species())
- returns `ok` (boolean): It has a mind now

```lua
ai.add(sheep, "sheep")
```

## ai.anims(thing, clips)

Which of the model's clips play for what the creature does (idle, walk, run...).

Anything left out plays the nearest one given (run, then walk, then idle).
- `thing` (InstanceId): A model this script spawned
- `clips` (table): {idle = "Idle", walk = "Walk", run = "Run", attack = "Punch", ...}

```lua
ai.anims(sheep, {idle = "Idle", walk = "Walk", run = "Run"})
```

## ai.attack(thing, target)

Goes for someone until told otherwise.

An order, until ai.free.
- `thing` (Thing): A model with a mind (ai.add)
- `target` (Thing): Whom

## ai.defineSpecies(species)

Adds or changes a species from a table (the keys of a species file).

Starts from the species of the same id when there is one. See docs/AI.md for the keys.
- `species` (table): {id = "wolf", ...}

## ai.doing(thing) -> action

The action it chose ("graze", "flee", "investigate"...), or nil without a mind.

The StartsDoing hook runs when it changes.
- `thing` (Thing): A model with a mind (ai.add)
- returns `action` (string|nil): The action

## ai.feel(thing, other, attitude?)

How it feels about someone (friendly, curious, fear, hostile, hunt, ignore).

Over what its species and team say.
- `thing` (Thing): A model with a mind (ai.add)
- `other` (Thing): About whom
- `attitude` (string, optional): The feeling

## ai.fetch(thing, target, run?)

Goes to a thing; the Arrived hook runs when it gets there.

An order, until ai.free.
- `thing` (Thing): A model with a mind (ai.add)
- `target` (Thing): What
- `run` (boolean, optional): Run

## ai.flee(thing, from)

Runs away from someone until far enough.

An order, until ai.free.
- `thing` (Thing): A model with a mind (ai.add)
- `from` (Thing): From whom

## ai.follow(thing, leader, distance?)

Stays close to someone wherever they go.

An order, until ai.free.
- `thing` (Thing): A model with a mind (ai.add)
- `leader` (Thing): Whom
- `distance` (number, optional): How close, metres

## ai.free(thing)

Forgets its orders and goes back to its own life.

It decides for itself again.
- `thing` (Thing): A model with a mind (ai.add)

## ai.goTo(thing, pos, run?)

Walks (or runs) somewhere and stays there.

An order: it keeps it until told otherwise or ai.free.
- `thing` (Thing): A model with a mind (ai.add)
- `pos` (Vec): Where
- `run` (boolean, optional): Run

## ai.hold(thing, pos?)

Stays put (here, or at a place) and faces trouble.

An order, until ai.free.
- `thing` (Thing): A model with a mind (ai.add)
- `pos` (Vec, optional): Where

## ai.knows(thing, other) -> knows

Whether it has noticed someone (seen, heard or smelled).

Memories fade: LostSight runs when it loses track.
- `thing` (Thing): A model with a mind (ai.add)
- `other` (Thing): Whom
- returns `knows` (boolean): It knows

## ai.learn(species) -> right

Its kind learns from every example so far; returns how many it gets right (0..1).

From now on that species leans towards what it was shown.
- `species` (string): The kind
- returns `right` (number): 0..1 of the examples it gets right

## ai.need(thing, need) -> value

Hunger, thirst or tiredness now (0 to 1), or nil.

nil when it has no mind or no such need.
- `thing` (Thing): A model with a mind (ai.add)
- `need` (string): "hunger", "thirst" or "tiredness"
- returns `value` (number|nil): 0..1

## ai.noise(pos, loudness?, by?)

A sound every mind near enough hears (a bark is 25, footsteps 2).

Minds that hear it get the Heard hook and may come to look.
- `pos` (Vec): Where
- `loudness` (number, optional): How loud
- `by` (Thing, optional): Who made it

```lua
ai.noise(Vec(4, 0, 2), 25, dog)
```

## ai.remove(thing) -> removed

Takes a thing's mind away (it stands still); false if it had none.

Its orders and memories go too.
- `thing` (Thing): A model with a mind (ai.add)
- returns `removed` (boolean): It had a mind

## ai.setInput(thing, name, value?) -> ok

A number its own decisions can use ("health", "loyalty"...); false if it has no mind.

Species actions can score by it.
- `thing` (Thing): A model with a mind (ai.add)
- `name` (string): The input
- `value` (number, optional): Its value
- returns `ok` (boolean): Set

## ai.setMood(thing, trait, value)

Sets boldness, curiosity, aggression or sociability, 0 to 1.

Its character: how it reacts to what it senses.
- `thing` (Thing): A model with a mind (ai.add)
- `trait` (string): "boldness", "curiosity", "aggression" or "sociability"
- `value` (number): 0..1

## ai.setNeed(thing, need, value?) -> ok

Sets hunger, thirst or tiredness (0 fine, 1 desperate); false if it has no such need.

Needs grow by themselves; it goes to eat, drink or rest.
- `thing` (Thing): A model with a mind (ai.add)
- `need` (string): "hunger", "thirst" or "tiredness"
- `value` (number, optional): 0..1
- returns `ok` (boolean): It has that need

## ai.setTeam(thing, team?)

Puts it on a team - same team friends, different teams enemies, 0 no team.

Teams decide who fights whom.
- `thing` (Thing): A model with a mind (ai.add)
- `team` (integer, optional): 0 for none

## ai.species() -> ids

Every species id ({"sheep", "cow", ...}).

Built-in ones and those from ai.defineSpecies or species files.
- returns `ids` (string[]): Species ids

## ai.teach(thing, action) -> ok

"In a moment like this, do that" - one example for its kind; false if unknown.

The example is what it senses now with that action. ai.learn uses them.
- `thing` (Thing): A model with a mind (ai.add)
- `action` (string): "graze", "flee", "rest"...
- returns `ok` (boolean): Taken

## ai.unlearn(species)

Back to its kind's instincts (the examples are kept).

Undoes ai.learn.
- `species` (string): The kind
