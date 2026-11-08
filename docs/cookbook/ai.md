# People and creatures

Three recipes for the characters that share the world with the player: a
guard with a plan, a crowd that finds its way, and villagers who decide
for themselves. Each builds a navmesh first: the walkable ground round
everything static, which every path and every agent walks on.

## A guard with a behaviour tree

A behaviour tree is a plan written as a tree: try this, else that; do
these in order. The guard walks a round of four posts and looks about at
each; come within 7 m and he comes after you; get 12 m away and he gives
up and goes back to his round. **B** prints the tree with what each node
last answered.

![A guard walking his round on the starter level](media/sentry.jpg)

```lua title="sentry.lua"
--8<-- "docs/cookbook/recipes/sentry.lua"
```

[Download sentry.lua](recipes/sentry.lua){ .md-button }

The tree is ticked once a frame, and every node answers `"success"`,
`"failure"` or `"running"`. The top is a `reactive_selector`: it starts at
its first child every tick, so "sees the player" is checked all the time,
even in the middle of the round, and when it holds it **pre-empts** the
round. The round is dropped where it was; an action that is dropped gets
its abort function (`stopChase` here, the third item of the chase action).
A plain `sequence` remembers where it was instead, which is what the round
wants: walk, wait, walk to the next post.

For a few clear modes with clear reasons to switch (Patrol, Chase,
Stunned), a state machine reads better: [guard_states.lua](recipes/guard_states.lua)
is the same guard as one. Every node type is in [AI](../AI.md).

## A busy market

Thirty shoppers walk from stall to stall and step round each other. A cart
parks in the middle of the square now and then; while it's there, their
paths go round it.

![Shoppers between market stalls](media/market.jpg)

```lua title="market.lua"
--8<-- "docs/cookbook/recipes/market.lua"
```

[Download market.lua](recipes/market.lua){ .md-button }

- `crowd.add` makes an agent that steers itself: it keeps to its path,
  slows for the people ahead and leaves room round it. Given a model, it
  moves the model and plays its walk and idle clips.
- `nav.build{dynamic = true}` builds the navmesh in square tiles, so
  `nav.obstacle` can cut a hole in it while the game runs: only the tiles
  under the cart are rebuilt, and agents heading through find a new way.
- The shoppers share their poses: thirty walkers are posed and skinned as
  a few copies of the walk, so they cost little more than one.

## Villagers with minds of their own

`ai.add` gives a model a mind of a species: it sees, hears, gets tired and
decides what to do, from what it knows. Six villagers wander, rest and
notice you. **H** shouts, and they turn to see what the noise was; **J**
asks the nearest one to follow you, and **J** again lets them go.

![Villagers on the starter level](media/villagers.jpg)

```lua title="villagers.lua"
--8<-- "docs/cookbook/recipes/villagers.lua"
```

[Download villagers.lua](recipes/villagers.lua){ .md-button }

The player isn't a mind, but the minds need to see them: `ai.actor` every
frame says where they are and what they are (a farmer, to the villagers'
eyes). Orders (`ai.follow`, `goTo`, `hold`, `flee`, `fetch`, `attack`)
override what a mind would do; `ai.free` hands it back its own life.

The species built in are sheep, cow, pig, chicken, horse, goose, cat, dog,
fox and farmer, each with its own speeds, senses and temperament, and who
it fears, hunts or likes. `ai.defineSpecies` adds your own. A mind can
also **learn**: `ai.teach(thing, "flee")` is one example of "in a moment
like this, do that", and `ai.learn(species)` makes its whole kind follow
the examples. See [AI](../AI.md).
