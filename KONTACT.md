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

## Where it pays most

In this order, by what was measured (the table for every demo and game is in the Kontact research document):

1. **Hits on characters**: swords, fists, arrows and bullets all ask "what did this line meet". On hit boxes 367
   of 1,383 strikes land on the skin, on the real faces 1,377. Nobody builds hit boxes.
2. **Dressed characters seen from close**: hair and clothes stay out of the body for about the cost of capsules.
3. **Hollow things that move**: a cup, a bucket, a barrow, a ring. Things fall in and stay in.
4. **Dents**: a blow leaves a notch that everything feels afterwards.
5. **Animation questions**: own arms out of own body, feet on a stair's real edge, a carried thing not in the chest.
6. **Soft things**: jelly rests on any shape and has weight on it.

Leave it off for walking crowds, broken pieces and very large piles (see "What it costs").

## The shapes

| Shape | What it is | Chosen when | Costs |
|---|---|---|---|
| Wrap (convex hull) | The model with a skin pulled tight round it | The model fills 90 percent or more of its wrap; every broken piece | Cheapest. Closes every hole |
| Distance map | A grid of numbers round the model: how far the nearest face is, negative inside | The model has dents or holes and can move | 128 KB at 32 cells a side; 1 MB at 64 |
| Triangles | The model's own faces | The thing never moves; a body that only rays meet | Nothing extra. Cannot move against other triangles |
| Capsule | A pill round a whole character | A character that walks | Cheapest. Is not the body |
| Bone pieces | The character's model cut into a closed piece per bone, each with its own triangles or map | Hits, cloth and hair on a character that bends | 0.2 s to cut once; misses up to a few cm at joints |

![A ring cut through: with one wrap a ball lies on a lid over the hole, with real faces it falls through](media/kontact/wrap-closes-holes.svg)

![A cup cut through with the grid round it: every corner stores the distance to the nearest face](media/kontact/distance-map.svg)

## The formulas

`p` is a point, `d` a distance in metres (negative: inside), `n` a direction of length 1, `step` the length of a
physics step in seconds.

**Reading the map** (8 numbers and a few multiplications):

```
d(p) = sum over the 8 corners of the cell p is in:  d[corner] * wx * wy * wz
       wx = x or (1 - x), the same for y and z;  x, y, z: how far p is across the cell, 0 to 1
n(p) = ( d(p + hX) - d(p - hX),  d(p + hY) - d(p - hY),  d(p + hZ) - d(p - hZ) ), made length 1;  h = half a cell
```

**Which shape a model gets:**

```
fill = volume of the model / volume of its wrap
fill >= 0.90: the wrap.    fill < 0.90: the distance map.    never moves: its triangles.
```

**When a surface point touches** (thing A's point `p`, read in thing B's map; then B's points in A's map):

```
d = d_B(p),  n = n_B(p)
v = vA + wA x (p - cA) - vB - wB x (p - cB)      how fast A passes B at p (v speed, w spin, c centre of mass)
p counts as a touch when   d <= 2 mm                       touching now
                      or   d <= 2 mm - (v . n) * step      closing: it touches within this step
handed to the solver:  point p, direction n, depth -d
```

![Thing A's surface points above thing B: those within 2 mm touch, those that close the gap this step count already](media/kontact/touch-rule.svg)

**Which points are never asked** (the points sit in groups, each inside a ball with middle `m` and radius `r`):

```
the whole group is skipped when   d_B(m) > r + reach
reach = 2 mm + ( |v at m| + (|wA| + |wB|) * r ) * step
```

![Surface points in groups inside balls: a ball that is far away is skipped with one reading](media/kontact/point-groups.svg)

**A hit, a bullet, a sole** (a line from `a` along `u`, on the model's own triangles):

```
the nearest t >= 0 with  a + t * u  on a face;  answer: the point, the face's direction, which bone piece
```

![A capsule on a stair edge with the foot drawn into the step, against the sole's own points finding the tread](media/kontact/feet-on-stairs.svg)

**A dent** (a ball with middle `c` and radius `r` pressed into the map, every cell near the ball):

```
d = max( d,  r - |cell - c| )
```

**A character's own body** (a point `p` on the surface of piece A, read in piece B; joined pieces are not asked):

```
depth(p) = max( 0,  -d_B(p) - what the two already overlap in the rest pose )
the way out is n_B(p);  the answer for a pose is the deepest p
```

**Jelly's weight on a solid** (a particle moved from `x` to `x'` by the solid during a sub-step of `h` seconds):

```
push on the solid = m * (x - x') / h
m = jelly's mass * (cells the particle is in) / (8 * all cells)      a corner is in 1 cell, an inner particle in 8
```

**A character's pieces:** every face goes to the bone that moves most of its corners; a bone with under a
hundredth of the model's faces gives them to its parent; every cut is closed with a cap.

![A head as a ball and capsules, with hair points ending inside the real nose and chin, against hair reading the real outline](media/kontact/capsules-are-not-the-head.svg)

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
- `pushOutSpeed` (m/s): the fastest two things that sit in each other are pushed apart, 0 by default (no cap); 3 lets things placed snugly in a room slide apart over a few frames.
  Jolt moves overlapping things apart rather than speeding them up, but by up to 4 cm a touch point each push round.
  With 6 rounds, furniture placed snugly in a house and jammed into a wall was moved tens of centimetres in one step,
  through thin walls: it seemed to explode out of the house (Kees, 19 Dec) [theory]. With the cap it slides out at
  about 5 cm a frame. Two things hooked into each other (rings that start linked) are pushed out of one side and
  into the other, and with the cap neither side wins: when a pair has been held by the cap for half a second, the cap
  grows back toward Jolt's own a quarter a step until it comes apart, then shrinks again. `KHY_PUSH_OUT_SPEED=0`
  gives Jolt's own for an A/B run.
- **Things that start inside each other** are named. When two things begin touching more than 3 cm deep while
  barely moving (`RigidWorld::Settings::overlapReportDepth`, `RigidWorld::takeDeepOverlaps`), the Problems list gets
  a line such as "Couch_01 (breakable 12, meteor_house.lua) and a body of drywall at (...) start 8 cm inside each
  other". The editor's view shows a red box at the spot for 30 s. Only the first 24 pairs are named; the view marks
  the newest 64. Move one of the two until they only touch.

**Cloth.** `RigidWorld::Settings::mapClothOnFaces` (on): cloth lies on the real surface of exact-shape bodies.

**Jelly.** Give `JellyBody::step` a list of `JellyBody::Solid`: a model's `DistanceMap` and where it stands.
The jelly has weight on what it lies on: after each step `JellyBody::pushes()` holds, for every solid, how hard the
jelly pushed and where. Pass it on with `RigidWorld::addImpulse(body, push.impulse, push.at)` and a jelly on a
plank bends the plank's balance like any other load.

**Carrying.** `khy/CarryFit.h` scores a grip by clipping depth and resting spots, to pick the pose that clips least.

## What it costs, and where not to use it

- A distance map is 128 KB per model at 32 cells a side. Details smaller than a cell are rounded.
- A very large pile of exact-shape things costs about 3 times a pile of wraps per step, though it comes to rest
  sooner.
- Walking characters keep a capsule. Broken pieces keep one wrap per piece. Exact contact loses in both.

Every case measured against the usual way (a blow on an arm, the raid, shirts with full protection, memory, online
pose history), and where Kontact is weaker rather than slower (joints, odd scales, poses that differ online), is in
"Where Kontact is slower", after "Fight hits on the skin" below.

## See what it does

`RigidWorld::touchView(body, out)` tells what every surface point of an exact shape did in the touch test right now:
never asked (its whole group was too far), read and too far, near but not counting, or counting as a touch, with the
way it is pushed and how far it is from the other thing's faces. The physics theory demo draws it: tick "Show the
touch points (real faces)" in its panel, or start it as `physics_theory --touch-points`; "Look closer at the real
faces" brings the camera to the rings on the pole. The faces that touch are tinted (nothing is drawn over them):
orange where they count as a touch, red where deeper than allowed, yellow where near; the panel counts the points
read and never asked. It is a view for pictures and tuning; a game does not need it.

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

A sleeveless shirt (1,440 points, cotton, 10 solver rounds) on a body that twists and bends for 5 s, then stands:

| The body is | ms a step while it moves | Shirt points inside the real body | Asleep after it stands |
|---|---|---|---|
| a ball and capsules | 0.97 | 172 (deepest 36 mm) | 1.1 s |
| its exact shape (Kontact), `mapCells = 64` | 1.19 | 1 (4.5 mm) | 3.7 s |
| a triangle mesh | 7.32 | 1 | 2.8 s |

Once asleep the shirt costs nothing in all three (0.003 ms). With Full protection (cloth kept out of cloth): 4.6,
8.9 and 16.6 ms while moving, asleep after 1.5, 3.0 and 2.5 s. Where it loses: the shirt takes longest to come
to rest on the exact shape, and with Full protection it costs twice the capsules. Give a whole body
`mapCells = 64` (1 MB): at the default 32 its cells are 2.8 cm and the shirt creeps over them for 10 s. A free garment needs more
solver rounds than a sheet: at the fabric's 6 it stretches under its own weight and slides off, at 14 and more it
jitters on an exact body; 10 held. `KHY_SHIRT_TABLE=1 khy_tests --gtest_filter=DistanceMap.AShirtOn*`.

On a character made with `addCharacter`, set `CharacterDesc::clothFeelsIt = false` when it wears cloth of its own.
A character's capsule is felt by cloth (it pushes curtains aside), and it is wider than the body: it squeezes a shirt
down off the shoulders within seconds. With the switch off its clothes feel the bodies you give them instead. Sew a
garment to the body where it would be sewn or held (`ClothDesc::pinned` on the collar, moved with
`setClothJoints`): a loose tube is thrown off the first time its fighter is shoved or steps onto rubble.

To see it: the cloth demo's **Faces** scene (`KHY_CLOTH_SCENE=faces cloth_demo`) shows the same body in the same
shirt and hair twice, on capsules and on its real faces; the shirt is tinted red where it is inside the body (hair
as small dots), with the count in the panel.

### In a fight

`physics_theory --raid` (demos/physics_theory/README.md): 8 players in a shirt and long hair each (34,560 points
together), 64 enemies, 32 props, rubble from a blow every third of a second, 20 s, all cores. On the cloud machine
(4 slow cores), ms a physics step, lower is better:

| | ms a step | 99 of 100 steps under | Shirt and hair points inside a body, worst moment |
|---|---|---|---|
| no shirts, no hair (fighters, props, rubble alone) | 2.5 | 3.2 | |
| the usual way (capsules, one wrap a prop) | 7.3 | 9.1 | 4,825 |
| Kontact (real faces) | 7.7 | 9.8 | 676 |
| Kontact with early rest | 7.7 | 11.0 | 695 |

So dressing 8 players costs about 5 ms here whichever way, Kontact costs 5% more than capsules, and it leaves a
seventh of the clipping. The enemies are capsules in every row: a walking body touches the floor and its neighbour,
and nothing finer pays.

A cloth point more than a cell from the faces reads its way out from the same 8 corners as its distance (G442, on
by default), not from six more samples; within a cell, where a wall can be thinner than a cell, it keeps the six.
The raid over 8 fights (`KHY_RAID_SEED=0` to `7`, build a9ea2e121) is faster in all 8: 12.86 -> 12.12 ms a step on
average (6% less). Fewer shirt and hair points sit inside a body on average (worst moment 838 -> 679), though 2 of the
8 fights end with more. Each fight gives the same counts run after run, so these are real, not noise.
`KHY_KONTACT_CLOTH_NORMAL=old` turns it off, for an A/B on the same build.

Dress a fighter with `ClothProtection::Basic`. `Full` (cloth against cloth and against itself) is for layers that
can cross: a cape over a coat, sheets on a bed. On a shirt worn on a body there is nothing to cross, and it costs:
the same raid on the cloud machine is 7.6 ms a step with Basic, 50 ms with Full on the eight shirts, and over 1.6 s
with Full and long hair lying on the shirts (the pass that undoes crossings, `ClothSystem::failSafe`, runs its
rounds out on one thread every sub-step). The cloth demo's Faces scene shows it in small: two figures, 22 ms a step
on the main PC, 21 of them that pass.

To watch it: the cloth demo's **Raid** scene (`KHY_CLOTH_SCENE=raid cloth_demo`), scaled down to 8 players and 24
enemies: four players in blue shirts are dressed the usual way, four in orange on their real faces, tinted red where
a shirt is inside a body, and a sign that counts both.

### Hits: where a blow lands

A sword, an arrow or a fist asks the physics what it hit and where (`RigidWorld::raycast`). On hit boxes the answer
is a point on a ball or a capsule; on an exact shape it is a point on the model's own faces. The cloth demo's
**Hits** scene (`KHY_CLOTH_SCENE=hits cloth_demo`) sends the same 2,940 strikes, straight from the front, at the same
body both ways and checks every answer against the drawn triangles. Cloud run, of the strikes that should land:

| | On the skin (within 5 mm) | Off the skin | Hit thin air | Went through |
|---|---|---|---|---|
| hit boxes (a ball and four capsules) | 367 | 965, worst 7.8 cm | 64 | 51 |
| the body's real faces | 1,377 | 0 | 0 | 6 (grazing an edge) |

A strike costs 0.22 millionths of a second on the hit boxes and 0.53 on the real faces (`physics_theory --raid`,
last lines): 72 fighters striking twice a second is under a ten-thousandth of a second of work each second, so the
price does not matter. Nobody has to build hit boxes: the model is the hit box.

A character that bends gets one piece of its own model per bone, moved with the bone as hit boxes are
(`khy/BonePieces.h`):

```cpp
auto pieces = khy::cutBonePieces(model);                      // once per model, at import
khy::BonePieceColliders hits;
hits.create(world, pieces, modelToWorld, skinMatrices);       // BonePieceUse::Hits: rays only, nothing is pushed
// every fixed step, after the animation, before world.step(dt):
hits.update(world, modelToWorld, skinMatrices, dt);
// a blow:
auto hit = world.raycast(from, dir, reach);
int bone = hits.boneOf(hit.body);                             // which part of the body it was
```

Every face goes to the bone that moves most of its corners, a bone with under a hundredth of the model's faces
gives them to its parent (fingers join the hand), and every cut is closed with a cap. `BonePieceUse::ClothAndHair`
makes the same pieces exact shapes that only cloth and hair feel; `Solid` lets props and stones meet the real skin.

Measured (tests `BonePieces.*`, cloud machine):

| | Strikes that should land | On the skin (within 5 mm) | Within 2 cm | Went through |
|---|---|---|---|---|
| an arm of two bones, straight | 230 | 230 | 230 | 0 |
| the arm bent 0.8 rad | 226 | 218 | 226 | 0 |
| the arm bent 1.6 rad | 230 | 220 | 227 | 0 |
| a whole body (80,213 triangles, 53 bones, 29 pieces), rest pose | 193 | 193 | 193 | 0 |
| the body with every bone turned up to 0.25 rad | 182 | 142 | 174 | 1 |

The truth in every row is the skin as it is drawn, blended between its bones. The misses are at the joints: the real
skin stretches from one bone to the next and the pieces do not, so a blow on an elbow or an armpit can land up to a
few centimetres off. For comparison, a capsule per bone on the hand-made arm of the test
`DistanceMap.HitsOnALimbThatBendsOnePiecePerBone` puts 174 of 687 on the skin. Cutting the body takes 0.2 s, its
shapes for hits 0.04 s, its shapes for cloth and hair 4.4 s (once, at import). Limits: a piece whose model has an
edge three faces share (one finger of this body) has no inside and is left out for cloth; a scale in `modelToWorld`
is not carried.

### Fight hits on the skin

`CombatWorld` (khy/Combat.h) finds hits with hurt boxes: a capsule round each bone, fatter than the arm inside it, so a
blow through the air beside a thin arm lands. Give a fighter its skin as well and the boxes only say who a strike can
reach; a box counts where the strike reaches the skin inside it (G1013):

```cpp
// once per model:
auto pieces = khy::cutBonePieces(model);
// every step, after the animation, with the hurt boxes:
combat.get(id).setHurtBoxes(boxes);                 // HurtBox::bone says which bone each rides (placeHitboxes fills it)
combat.get(id).setSkin(&pieces, modelToWorld, skinMatrices);
auto events = combat.step(dt);
// events[i].onSkin: it met the skin; .piece: which bone piece; .point: on the skin; .rest: the same spot in the piece's
// rest space (a wound mark that stays put in any pose, and what goes online: docs/NETWORKING.md "Limb hits")
```

Measured (tests `LimbHits.*`, cloud machine): a blow 7 cm in front of an arm, inside its 9 cm hurt box, lands with the
boxes alone and misses with the skin; a blow through the arm lands on the skin (x 0.351 where the skin is, not 0.310 on
the box). `CombatWorld::skinMissedLastStep()` counts the hits the boxes alone would have given in the air.
`CombatWorld::setSkinHits(false)`, or `KHY_SKIN_HITS=0`, goes back to the boxes alone, for an A/B.

### Where Kontact is slower

Kontact is the better answer for where things touch. It is not always the cheaper one. Measured so far:

| Where | The usual way | Kontact | Source |
|---|---|---|---|
| A step that a blow lands on one arm (2 pieces, 2,448 triangles) | 0.0017 ms (hurt box) | 0.032 ms (skin) | cloud, this test |
| One ray strike on a body | 0.22 millionths of a second | 0.53 | "Hits" above |
| The raid: 8 dressed players, 64 enemies | 7.3 ms a step | 7.7 ms (5% more) | "In a fight" above |
| Shirts with full protection (`ClothProtection::Full`) | 7.6 ms (Basic) | 50 ms | "In a fight" above |
| A very large pile of exact shapes | one wrap each | about 3 times a step | "What it costs" above |
| Memory | a capsule | 128 KB a model (distance map) | "What it costs" above |
| Cutting at import | none | 0.2 s pieces, 4.4 s cloth shapes | "Hits" above |
| Online: the host's pose history | 32 ticks of boxes | 32 ticks of (bones + 1) matrices: 110 KB for a body of 53 bones | khy/LimbHits.h |

And where it is weaker rather than slower:

- Joints. The pieces are cut per bone and do not stretch: the bent arm puts 218 of 226 strikes on the skin, a whole body
  with every bone turned 142 of 182 (within 2 cm: 174). A blow on an elbow or an armpit can land a few centimetres off.
- Walking characters keep a capsule, and broken pieces keep one wrap each: exact contact loses in both.
- A scale in `modelToWorld` that is not the same along every axis is not carried by the pieces, and the skin test then
  poses every point of the piece (slower).
- Online, a pose that differs between host and client (procedural parts) moves the point; see docs/NETWORKING.md
  "Limb hits".

The skin test in a fight is paid only by hurt boxes a strike already touches, a handful a second in most fights: 72
fighters landing twice a second is about 4.6 ms of work each second, under a tenth of a millisecond a frame at 60 Hz.
It finds the nearest skin point in the bone's own space, so nothing is posed (that made it 2.9 times faster: 0.090 ->
0.032 ms the step a blow lands).

## Kontact for the body: a character's own arms out of its own body

A prototype (Kees 2026-12-02: "his own arms can clip through himself ... they can touch, but they cannot go
through each other"). `khy/BodyContact.h` cuts the body model into a piece per bone (khy/BonePieces.h), gives each
piece an exact map of its inside, and says for any pose how deep one piece is inside another, where, and the way
out. No physics world is needed; it is a question an animation pass asks.

The rules:

- Pieces joined at a joint ignore each other (forearm and upper arm, foot and shin). An upper arm also ignores the
  chest piece its collar bone hangs on.
- What already overlaps in the model's rest pose is allowed that much and no more.
- `ignore(boneA, boneB)` switches any other pair off, `contact(...)` on again.
- Two hands on one weapon are joined by it: each arm leaves the other hand and its fingers out.

The weapon styles use it (applyWeaponForm's `self`, Lua `combat.bodyContact(id)`): each elbow swings round its
shoulder-hand line, at most 30 degrees a frame, to the nearest place the arm is clear; where no elbow place clears
it the weapon (both hands stay on it) or the free hand gives way, up to a third of an arm's length. Try it:
`KHY_OPTION_FORM_TRY=1` in the dungeon demo, R switches it on and off, the panel shows the centimetres inside
(`KHY_OPTION_BODY_CONTACT=0` starts with it off).

Measured on the mannequin (tests/test_body_contact.cpp, each style's guard and four attacks, the deepest an arm is
inside the body in the worst frame; cloud machine):

| | as the style places it | with Kontact for the body | cost a frame, first version | cost a frame now |
|---|---|---|---|---|
| spear | 3.9 cm | 0 | 0.8 ms | 0.20 ms |
| halberd | 7.3 cm | 0 | 1.1 ms | 0.22 ms |
| longsword, high guard | 7.3 cm | 3.5 cm | 3.2 ms | 0.9 ms |
| longsword, plough | 7.3 cm | 3.7 cm | 5.3 ms | 1.3 ms |
| longsword, ox | 7.3 cm | 3.7 cm | 3.2 ms | 0.9 ms |
| sabre, free hand on the hip | 0 | 0 | 0.13 ms | 0.10 ms |
| walking in the guard, the legs | 0 | (not moved) | | |

What made it 3 to 5 times cheaper (5 Dec), with the same centimetres: fingers and toes are left out (the palm and
the sole stand for them: 19 pieces, not 43), a piece is felt with a point every 3.5 cm, not every 2 cm, and last
frame's answer is tried first, so a frame that is like the one before needs two checks, not a search. The longsword
stays dear because it is never clear, so it searches every frame: solving its keys also makes it cheap.

What it does not do yet, honestly:

- The longsword is halved, not solved. Its lower arm crosses the trunk to reach the grip; the weapon gives way 19 cm
  at most and that is not always enough. The next step is the style's own keys (the grip farther from the body) or
  moving the trunk, not a longer give.
- Cost: 0.2 thousandths of a second a frame for a fighter whose pose it can clear, about 1 for one it cannot (cloud
  machine). Eight players are affordable; a crowd is not. The cut takes 0.8 s for the mannequin, once per body model.
- Only the arms are moved. Legs are measured (clear in the walk tested) and not corrected.
- Fingers and toes are left out (BodyContactOptions::fingers switches them on).
- khy::BodyShape does the same job with capsules for khy's human arm solver; the two are not joined up.

## Dents

`world.dent(body, centre, radius)` presses a ball-shaped dent into a body with an exact shape, in place: what a
hit leaves in metal. The grid of distances is changed where the ball is (one comparison per cell), and the body's
surface points in the ball move to the dent's floor. Measured on a steel plate of 64 cells a side
with points every 2 cm, the whole call on the body: 0.6 ms on the cloud machine, against 0.44 s to bake the shape
again (about 700 times cheaper). The grid alone is a few millionths of a second; fitting the balls round the moved
points and finding the plate's thickest part again are the rest. Afterwards a small
box rests 4 cm lower, in the dent, and a silk sheet sags into it. A convex wrap cannot hold a dent at all, and a
triangle mesh cannot be used on a body that moves.
Limits today: other exact-shape bodies, boxes, balls and cloth feel the dent; capsules and wraps still meet the
body's wrap. The drawn model is not changed (the game moves its vertices). The body must not share its shape
(no `shareKey`). A plate with wide flat faces needs `mapPointSpacing` (2 cm) or small things fall between its
points. Bending a whole thing (a bar that folds) is not covered: that changes the shape everywhere.

To see it: the cloth demo's **Dent** scene (`KHY_CLOTH_SCENE=dent cloth_demo`): the same steel plate twice. A ball
presses the same four dents into both. On the usual plate (one wrap) the dents are only drawn and the silk and the
blocks stay on the old top; on the plate with its real faces they sink in.

## A trial: the still part of a heap rests early

In a big heap most pieces lie still long before the last one does, yet the solver keeps working on all of them
until the whole heap is quiet. `RigidWorld::Settings::stillPartsRest` (off by default, `KHY_STILL_PARTS_REST=1`
to try it in any game) holds a piece that has been still for half a second: it is no longer solved and what
lies on it lies on it as on the floor. It is let go the moment something moving touches it, something fast
comes near, what touched it leaves, or the game moves or removes it or its neighbour. Measured on the cloud
machine, one core, a pile of 600 dented pieces: 7.5 ms a step becomes 2.4 ms and the heap is at rest after
7.0 s instead of 14.7 s, with the heap the same height. With plain wraps the same pile goes from 1.5 to 0.5 ms.
It works for any shape, not only exact ones. It stays a trial until it has been seen in the two games.
`KHY_STILL_PARTS_LOG=1` (with the trial on) logs once a simulated second how many pieces are held and why held
pieces were let go. The bench report's `counts` give awake bodies, held bodies and touching pairs a frame.
For the pieces let go as "fast" it also logs what touched them: its speed where it touched, its own speed, its spin
and how fast it came in. What is moving fast lets go the held pieces ahead of it before each step, so a piece a blast
or a split sets flying between two steps knocks them away as it would sleeping ones (G480).
A smash with the trial on does not replay the same as with it off: a held piece is a different body to the solver
than a sleeping one, and in Chaos Buddies the walls take damage from any touch over 0.5 m/s, so settling rubble
grinds on them and blows the first small difference up (cloud n130, the same smash with its aims 0.3 m apart:
48%, 26% and 7% of the red base with the trial off; 7%, 33% and 41% with it on). `KHY_BLAST_LOG=1` logs each
blast, each step that takes from what still stands (contact hits, settling, weight) and each damaging hit, for
comparing two such runs line by line; Chaos Buddies' smash run takes `KHY_OPTION_SMASH_NUDGE=m` for another sample.
