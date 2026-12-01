# Kontact: exact contact with no hand-made hitboxes

Kontact is how Khymera gives a moving thing its collision shape. You do not build hitboxes. The engine makes an
exact shape once when the model is imported and chooses per model what is cheapest and still exact.

It is a set of rules on top of the Jolt physics library, not a new kind of physics. The measurements behind every
claim here, the losses included, are in `research/contact-theory.md` and the Kontact research document.

## What you get

| You have | The usual way | With Kontact |
|---|---|---|
| A ring, a cup, a pipe, a chair | One convex wrap: the hole has an invisible lid | Balls fall into the cup, rings go over a pole |
| A character | Hand-made boxes for hits | Hits and feet on the real body; a capsule for walking |
| Cloth over a prop that can move | Cloth lies on the prop's wrap | Cloth sinks into a bowl and through a ring, and costs less |
| Jelly | Knows the floor and balls | Rests on any model you give it |
| Rubble and piles | Stay awake, sink into each other | Go to sleep together, stay within the allowed overlap |

## How to use it

**Bodies.** Ask for `RigidWorld::Shape::Automatic` and give the model's points and triangles. A model that fills at
least 90 percent of its convex wrap keeps the wrap. One with dents or holes gets a distance map (its real surface).
The mesh must be closed: every edge shared by exactly two faces.

**The five rules** are always on for exact-shape bodies: predict one frame, never pass tolerance, a lasting touch
is remembered, balanced groups rest, prepare at import.

**Settings a game can change**: in the editor under Game settings > Physics, kept in `game.json`:

```json
"physics": { "overlapAllowed": 0.01, "solverSpeedRounds": 10, "solverPushRounds": 6 }
```

- `overlapAllowed` (m): how deep two things may sit in each other. 0.02 is the engine's own; 0.005 to 0.01 suits
  games with rubble; 0.001 keeps piles within millimetres and costs more.
- `solverPushRounds`: 2 is the engine's own. 6 frees pieces jammed deep into each other in a heavy wreck or pile at
  next to no cost. `solverSpeedRounds` (10) makes tall stacks stiffer when raised, and costs more.

**Cloth.** `RigidWorld::Settings::mapClothOnFaces` (on): cloth lies on the real surface of exact-shape bodies.

**Jelly.** Give `JellyBody::step` a list of `JellyBody::Solid`: a model's `DistanceMap` and where it stands.

**Carrying.** `khy/CarryFit.h` scores a grip by clipping depth and resting spots, to pick the pose that clips least.

## What it costs, and where not to use it

- A distance map is 128 KB per model at 32 cells a side. Details smaller than a cell are rounded.
- A very large pile of exact-shape things costs about 3 times a pile of wraps per step, though it comes to rest
  sooner.
- Walking characters keep a capsule. Broken pieces keep one wrap per piece. Exact contact loses in both.

## See what it does

`RigidWorld::touchView(body, out)` tells what every surface point of an exact shape did in the touch test right now:
never asked (its whole group was too far), read and too far, near but not counting, or counting as a touch, with the
way it is pushed and how far it is from the other thing's faces. The physics theory demo draws it: tick "Show the
touch points (real faces)" in its panel, or start it as `physics_theory --touch-points`; "Look closer at the real
faces" brings the camera to the rings on the pole. Orange points count as a touch, yellow are near, white were read,
grey were never asked. It is a view for pictures and tuning; a game does not need it.

## Try it and measure it

- `./khy demo physics_theory`: the same drop three ways, side by side, with the numbers.
- `physics_theory --bench`, or the button "Run the benchmark" in that demo: five tests on one processor core, no
  graphics card, the usual way against Kontact. Writes `kontact-bench.txt`.

## Hair and cloth on a character

Hair guides and cloth are soft bodies; both read the exact shape of what they lie on. For a character, make the
head (or the whole bust, an arm, the torso) one body with `Shape::DistanceMap`, `Motion::Kinematic` and
`clothOnly = true`, and move it with the skeleton. Measured on a turning bust with nose, ears, chin and shoulders,
1,000 long hair guides (18,000 points), one core, lower is better:

| The head is | ms a step | Guide points inside the real head |
|---|---|---|
| a ball and two capsules (the usual way) | 2.8 | 1,909 (deepest 28 mm) |
| its exact shape (Kontact) | 4.2 | 0 |
| a triangle mesh (the usual exact way) | 34.3 | 1 |

So it costs half more than capsules and removes the clipping; against the usual exact way it is 8 times cheaper.
With 160 guides: 0.40, 0.58 and 5.4 ms. `KHY_HAIR_TABLE=1 khy_tests --gtest_filter=DistanceMap.HairOn*` prints
the whole table. Capsules fitted by hand to one head would clip less than this ball and two capsules, but a
nose, ears and a jaw are never capsules.

## A trial: the still part of a heap rests early

In a big heap most pieces lie still long before the last one does, yet the solver keeps working on all of them
until the whole heap is quiet. `RigidWorld::Settings::stillPartsRest` (off by default, `KHY_STILL_PARTS_REST=1`
to try it in any game) holds a piece that has been still for half a second: it is no longer solved and what
lies on it lies on it as on the floor. It is let go the moment something moving touches it, something fast
comes near, what touched it leaves, or the game moves or removes it or its neighbour. Measured on the cloud
machine, one core, a pile of 600 dented pieces: 7.5 ms a step becomes 2.4 ms and the heap is at rest after
7.0 s instead of 14.7 s, with the heap the same height. With plain wraps the same pile goes from 1.5 to 0.5 ms.
It works for any shape, not only exact ones. It stays a trial until it has been seen in the two games.
