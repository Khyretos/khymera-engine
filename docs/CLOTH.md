# Cloth

Capes, flags, curtains, blankets, sheets, tablecloths and nets. Cloth lives
in a `khy::RigidWorld` next to the rigid bodies and characters, so it drapes
over boxes, catches balls and gets pushed aside by people walking through it.
The API is in [`khy/Cloth.h`](../engine/include/khy/Cloth.h) and
`RigidWorld::addCloth`. The demo is [demos/cloth_demo](../demos/cloth_demo/README.md).

## Which solver, and why

Cloth is simulated by **Jolt Physics' soft bodies**, the same MIT library
that already runs the rigid bodies. Its cloth solver is position-based
(XPBD) with stretch, shear and bend constraints, long-range tethers,
skinned back-stops and vertex-against-shape collision with CCD.

**FEMFX was looked at and not used for cloth.** FEMFX solves volumes made
of tetrahedra (jelly, rubber, breakable hero objects). A sheet of cloth has
no volume. Built from tetrahedra it would need paper-thin elements, which
are slow and unstable. FEMFX stays the engine's tool for deformable solids
([PHYSICS_BRIDGE.md](PHYSICS_BRIDGE.md)).

What Jolt doesn't have, the engine adds: collisions of cloth with itself
and with other cloth (the part that stops clipping), air drag and wind,
friction between fabrics, and fabric presets that look and move like the
real thing.

## Making cloth

```cpp
#include "khy/RigidWorld.h"

khy::ClothDesc curtain;
curtain.mesh = khy::clothGrid(glm::vec3(0, 2.4f, 0), 1.6f, 2.2f, 24, 32);   // hangs down
curtain.fabric = khy::clothFabric("linen");
for (int c = 0; c < curtain.mesh.columns; ++c)
    curtain.pinned.push_back(khy::clothGridIndex(curtain.mesh, c, 0));      // on the rod
khy::RigidWorld::ClothId id = world.addCloth(curtain);

// every frame, after world.step(dt):
world.clothPositions(id, positions);          // one per mesh vertex, world space
```

- `clothGrid(center, width, height, columns, rows, right, down)` makes a
  rectangle. `down = (0,-1,0)` hangs it like a curtain, `down = (0,0,1)`
  lays it flat like a sheet. UVs are in metres.
- `clothNet(...)` is the same grid as threads only (a hammock, a tennis
  net). `ClothDesc::contactMass` makes a net feel as heavy as its frame
  holds it (a tennis net: about 5 kg), so a ball stops instead of
  punching through.
- `pinned` vertices don't move. With `setClothJoints(id, {matrix})` they
  follow a moving joint (a flag on a moving pole).
- A cape or skirt: give `skin` (up to four joints and weights per vertex)
  and `bindPose`, then call `setClothJoints` with the joints' world
  matrices every frame. `maxDistance` says how far a vertex may swing from
  its skinned place; back-stops keep it from going behind the body.
- `setWind(velocity)` blows on every cloth. `ClothDesc::wind` scales it
  per cloth (0 for cloth indoors).
- `RigidWorld::BodyDesc::clothOnly` makes a body only cloth sees: the arms
  and legs of a mannequin, a cape's body proxy.
- Characters (`addCharacter`) carry a collider only cloth sees, so walking
  into a curtain pushes it aside. Rays and character queries ignore cloth. `CharacterDesc::clothFeelsIt = false`
  turns it off for a character that wears cloth of its own (the capsule is wider than the body and pushes a shirt
  off it); give its body to the cloth as `clothOnly` bodies instead (docs/KONTACT.md).

Drawing: `DynamicMeshRenderer::drawCloth(ctx, fabric)` (in
`khy/SphereImpostors.h`) draws the mesh two-sided with the fabric's look
(`engine/shaders/cloth.frag`). The cloth demo shows how it rebuilds the mesh each
frame from `clothPositions` and `clothNormals`.

## Fabrics

`clothFabric(name)` gives a tuned preset. Copy it and change what you like.

| Preset | Feels like | Looks like |
| --- | --- | --- |
| `silk` | very light (60 g/m²), floats down slowly, drapes in soft folds | satin weave, gloss along the threads |
| `satin` | light, slippery, flowing | satin weave, strong thread gloss |
| `cotton` | the default: 150 g/m², ordinary folds | plain weave, matte |
| `linen` | a little stiffer than cotton, crisp folds | plain weave |
| `denim` | heavy (450 g/m²), stiff, few big folds | twill (the diagonal ribs, white weft) |
| `wool` | heavy, soft, thick (16 mm), grips | knitted loops, fuzzy sheen at the edges |
| `fleece` | thick and soft | fuzzy, strong sheen |
| `leather` | heavy and stiff, barely stretches | smooth, no weave |
| `canvas` | stiff, heavy | coarse plain weave |
| `net` | threads, light, springy | drawn as threads |
| `rubber` | stretchy, bouncy | smooth, no weave |

How the numbers work: `density` is real (kg/m²). `stretch`, `shear` and
`bend` are **softness**: 0 is as stiff as the solver can make it, 1 means
each solver sub-step fixes about two thirds of the error, 100 about 2%
(very floppy). Softness is scaled by each vertex's mass and the sub-step,
so a fabric feels the same at any mesh resolution. `airDrag` scales air
resistance (it is what makes silk float and a flag fly), `thickness` is
the collision radius of every vertex, `maxStretch` caps how far the
tethers let it stretch. The look fields (`color`, `roughness`, `sheen`,
`weave`, `weaveScale`, `fuzz`, `specular`) only change how it's drawn.

The weave fades to its average colour where a thread is smaller than a
pixel, so fabric never shimmers in the distance (no dithering, no
temporal tricks).

## No clipping: protection levels

Clipping (cloth through a body, through other cloth or through itself) is
off by default. `ClothDesc::protection` (or `setClothProtection` at run
time) picks how hard the engine works at it:

| Level | What it does | When to pick it |
| --- | --- | --- |
| **Full** (default) | Everything below, plus cloth against cloth and against itself: every vertex kept `thickness` from every triangle, every edge from every edge, with friction. Anything that went through between two steps is put back on the side it came from (continuous: fast folds don't slip through), the pass repeats until nothing is crossed, and it runs once more after every step so what's drawn is clean. While it is undoing crossings, it also runs between the solver's sub-steps (below). | Anything the camera looks at: capes, blankets, a bed, curtains people walk through. |
| **Basic** | Vertices are balls of `thickness` (cloth rests *on* things), tethers stop it being stretched through a collider, back-stops keep capes off the body. No cloth-against-cloth. | Lots of background cloth that never folds onto itself or other cloth: distant flags, awnings. |
| **Off** | Raw Jolt, no extras. | You're measuring, or the cloth is tiny and far away. |

What Full has been checked against (`tests/test_cloth.cpp` and runs of the
demo scenes, counting exactly how many edges pass through triangles):

- A sheet dropped on a sheet, and a denim throw dropped from a metre onto a
  silk sheet on a wool blanket: **zero crossings at every moment**.
- The six fabrics dropped over a ball and flown as banners in gusty wind,
  in 12 one-minute runs with different starting points and winds: never
  unstable, never crumpled up.

### Layers pressed together: sub-steps

The solver (Jolt) and the pass (the engine) take turns: Jolt keeps cloth
out of solids, the pass keeps cloth out of cloth. Where a solid presses
layers together (three sheets draped over a ball, a bed), Jolt pushes the
lower sheet up through the upper one every step, and the pass puts it
back. Done once after the whole step, that fix is big: the fabric around
it is stretched, the solver springs back from it, and the layers work
their way through each other. Letting such vertices go as "tangled"
(what the pass used to do) left the sheets through each other for good.

So while the pass is undoing crossings, each physics step is cut in
`RigidWorld::Settings::clothSubsteps` (6 by default) and the pass runs
between the cuts (each cloth's solver iterations are shared out over
them). Every fix is then small, and the layers are kept apart as they are
pressed together. Once nothing has been undone for half a second, steps
go back to one piece. No fix moves a vertex more than a few thicknesses
in one pass, so pressed layers can't build up energy and fly apart.

Edges through other cloth, three sheets (silk, cotton, denim, 32 x 32)
dropped together over a ball, counted every third step for 6 s
(`tests/test_cloth.cpp` has a smaller version):

| clothSubsteps | Three sheets over a ball | 64 x 64 blanket piling on the floor |
| --- | --- | --- |
| 1 (the pass after each step only) | 367,000 | 2,300 |
| 2 | 7,500 | 1,400 |
| 6 (default) | 272 | 118 |

The cost is the pass running up to six times a step, only while it is
undoing crossings (the table below). Set `clothSubsteps = 1` to go back
to one pass a step, with the old "let go" behaviour. The rigid bodies are
stepped in the same sub-steps meanwhile (more exact, and more costly with
many bodies).

### Sub-steps where it matters

Most of what the pass costs is its search for pairs (vertex against
triangle, edge against edge), and between sub-steps almost all of it finds
nothing: on the cape 0.6% of the vertices are moved by the pass, in a
64 x 64 heap 0.5%. So between sub-steps
(`RigidWorld::Settings::clothSubstepFocus`, on by default) the pass only
looks at patches (32 triangles) that it pushed or undid something in
during the last 16 passes, and their neighbours. After every whole step
it still searches all of it, so nothing that crosses somewhere quiet is
left crossed. `KHY_CLOTH_FOCUS=0` (or the demo's "Sub-steps only where it
matters" toggle) searches everywhere, as before.

Measured in the cloud (one CPU thread; time in the pass over the whole
run; edges through other cloth counted as in the table above):

| Scene | Everywhere | Focus | Crossings left |
| --- | --- | --- | --- |
| Cape, running | 100% | 70% | 0 / 0 |
| 64 x 64 heap on the floor | 100% | 76% | 0 / 0 |
| One 32 x 32 sheet | 232 ms | 87 ms | 0 / 0 |
| Bed (all pressed together) | 100% | 100% | 0 / 0 |
| Three 32 x 32 sheets over a ball, 6 s | | | 0 everywhere, 0 focus (8,846 with the pass only after each step) |

The bed stays the same because nearly all of it is touching. A patch also
counts as busy where it moved more than half a thickness since the last
pass (`kBusyMotion`). Without that, a throw dropped onto sheets already at
rest touched nothing busy, nobody looked between the sub-steps, and it fell
right through them (Kees's bed, up to 654 edges through;
`ClothSettle.TheBedsLayersStayOnTopOfEachOther`). In frame
time the cloud's medians are noisy (the cape went from about 7.9 to
6.5-6.9 ms on its slow CPU); the numbers to go by against the 16.7 ms of a
60 fps frame are soucouyant's `khy_bench --filter cloth_` with
KHY_CLOTH_FOCUS=0 and 1.

**Worst frames.** What still costs is the half second of six passes a
step that starts after any crossing is undone: on the cape a single fold
flipping through is enough (cloud, per step: about 5 ms before, 30-80 ms
for the next few updates). Starting them later or with fewer sub-steps
was tried and lets layers through (three sheets over a ball: 92 edges
through each other became 336-522), so the default stays. Fewer of them
only once the layers lie still is an option: "Fewer sub-steps at rest"
below.
`RigidWorld::setClothSubsteps()` (the demo's "Sub-steps while undoing
crossings") is the game setting for slower machines: at 3 the cape's p95
step is about a third lower. Sub-steps now also stop as soon as nothing
touches anything (a sheet thrown up again), instead of after half a
second: there a 64 x 64 sheet's step went from about 8 ms back to 2.6 ms
in the cloud. Making each pass cheaper (the cape's search looks at about
16 grid entries for every pair it keeps) is the next lever.

### Fewer sub-steps at rest

A made bed is the costliest scene by far, and not because much goes
wrong in it: in its first 14 s the pass undoes 13 crossings. But every
one of them turns all six sub-steps on for the next half second or
longer (longer each time it happens again soon after), so the bed takes
six passes a step in three of every four updates it is awake. Sub-steps
are there for cloth that is *pressed* through cloth while it moves: a
throw landing, sheets draped over a ball. Layers that lie still need
fewer.

`RigidWorld::Settings::clothRestSubsteps` (0 = off, the default; 3 is
the count to try) is that: once all the cloth has been still for a
quarter second (`kRestAfter`, 15 updates), a step is cut in that many
sub-steps instead of `clothSubsteps` (6). Still means that nothing was
undone, and that no awake vertex moved more than half the thinnest
cloth's thickness between two passes at the rest count (`kRestMotion`).
Anything falling, landing or blown about is not still and gets all six
from the next update on. A new cloth starts the quarter second again.
And if a crossing is undone at the rest count, that count is not used
again until the cloth has slept or half a minute has gone by, so a scene
it does not suit pays for it once, or once every half minute while its
cloth stays awake. Only counts up to half of `clothSubsteps` are taken
(1 to 3 of 6); a higher one is the same as 0.

Measured in the cloud (4 threads, CPU search; the cloth pass per update
over a scene's first 14 s (Hair: 4 s), against the 16.7 ms of a 60 fps
frame; "crossings undone" is what the pass put back, off / 3 at rest):

| Scene | Off | 3 at rest | Updates at 3 | Crossings undone |
| --- | --- | --- | --- | --- |
| Bed (3 layers, all touching) | 12.9 ms | 11.1 ms | 58 | 13 / 15 |
| Tailor (a T-shirt on a mannequin) | 2.4 ms | 2.3 ms | 14 | 5 / 5 |
| Fabrics, Cape, Stress, Nets, Hair | 5.2, 1.2, 4.9, 0.9, 0.4 ms | the same | 0 | the same cloth, bit for bit |

The other five never get there: their cloth is moving, or nothing is being
undone and they take no sub-steps at all. In 79 more runs (second
throws from 0.1 to 1 m at many delays, a ball dropped on the layers, a
ball rising under them, heaps, a slope, wind, a box dragged over them)
no scene that stays apart without it clipped with 3 at rest. The scenes
that clip anyway (the box, one heap, one second denim throw) clip as
much either way, within their run-to-run scatter. It saved 2% of the
passes over all; two second throws from a metre cost 14 to 16% more,
because a crossing at the rest count starts the half second of all the
sub-steps again. The numbers to go by are soucouyant's
(`tools/benchmarks/profile.sh` with and without `KHY_CLOTH_REST_SUBSTEPS=3`).

It is off by default because it is a trade and a small one. What was
tried on the way (cloud):

- **A looser "still"** (a quarter second after the last crossing, and
  nothing moving more than its own thickness between two passes) made the
  bed a third cheaper (11.9 to 7.9 ms) and the shirt nearly half. But it
  lets a second throw land at 3 sub-steps: a wool throw (16 mm) dropped
  from 0.4 m on a throw that had landed a third of a second before went
  through the layers for good (1,480 edges through in that one update,
  none at 6). Wool falling at two of its own thicknesses an update is
  eight of the silk sheet's (4 mm) under it, which is why the thinnest
  cloth is the measure. A bed is rarely that still while it settles, so
  most of the gain went with it.
- **4 or 5 at rest.** Nothing crosses at the rest count, so nothing ends
  it. The layers are only pressed closer, and go through each other in
  the update the sub-steps stop: a second denim throw from a metre left
  2,200 edges through at 5 where 6 and 3 left none. So counts above half
  are not taken.
- **2 at rest.** No better than 3 (measured with the looser rule): a
  shirt's armpit crosses after two updates at it and goes back to all
  six, and the bed costs the same as at 3.
- **No quarter second's wait.** The shirt crossed at 3 right after a
  crossing was undone: what was just put back has not settled yet.
- **Looking only where a crossing was undone** between sub-steps (instead
  of everywhere the pass moved something lately): the bed's 13 crossings
  became 1,739. Resting contact has to be looked at every pass.

`KHY_CLOTH_REST_SUBSTEPS=3` turns it on without a rebuild (in the demo
the "Sub-steps while layers only rest" slider does too; the variable
wins while it is set). With 0 nothing changes: every scene's
`KHY_CLOTH_CHECKSUM` is that of the build before it. `KHY_CLOTH_TIMING=1`
says how many updates ran at the rest count and how many crossings were
undone, which is how to check a scene of your own: fewer passes and
about as many crossings undone (the bed's 13 against 15 is scatter;
layers let through show as thousands) means it suits it. The tests are
`Cloth.LayersAtRestTakeFewerSubstepsAndStayApart`,
`Cloth.AThrowLandingOnLayersAtRestGetsAllTheSubsteps`,
`Cloth.ACrossingAtTheRestCountEndsIt` and
`Cloth.RestSubstepsAboveHalfOfThemAllAreOff`.

**Known, and not from this option:** a second throw landing on a throw
that has not settled can go through the layers for good, with all six
sub-steps (denim from a metre, let go 10 to 18 updates after the first:
1,500 to 2,400 edges through). `Cloth.DISABLED_ASecondThrowOnAThrowStillLandingStaysApart`
shows it.

### Coming to rest

Real cloth lying on cloth doesn't quite touch, and it stops moving within a
second or two. The pass behaves the same way. Layers closer than
`thickness` that haven't gone through each other aren't pushed back out to
the full thickness every pass. From 0.8 x `thickness` upwards (`kRestBand`)
they are only kept from coming closer. Pushed out each pass, the solver
pulled them back the next step, and a shirt's armpit jittered at up to
770 mm/s and never rested. A wider band (0.5) let three sheets pressed
over a ball slip through each other.

An edge already right through the cloth is put back every few updates
(untangle). The exception is when it goes through a triangle next to it
(one of the triangle's corners is joined to the edge's ends). That is a
sharp crease at the mesh's resolution, not a tangle: pushed out, it folds
back again. `KHY_CLOTH_UNTANGLE_CREASES=1` undoes those too, and
`KHY_CLOTH_UNTANGLE=0` turns untangling off.

Untangling looks at every edge against the triangles near it, so in a
scene with many cloths it was the biggest single cost, all of it every
fourth update (the stress scene's 16 sheets: 12 ms in one update, then
nothing for three; the cloth_tour hitches, PF3). It now runs on every
thread and gives the same cloth, bit for bit: the threads only look for
edges through a triangle, against the cloth as it is (few are); then,
one after another as before, those are put back, and so is any edge that
what an earlier one moved could have changed (one of its ends moved, or
it reaches the cells of a triangle that moved). Every other edge would
only see what its thread saw, so it is passed over. Each triangle's
normal and bounds are worked out once for the threads, and a triangle
whose bounds are a millimetre clear of the edge's is skipped (a
triangle squeezed nearly into a line is not: its arithmetic is rounding
noise, so only the real test may judge it).
`KHY_CLOTH_UNTANGLE_LOOK=0` skips the look and puts every edge to the
real test on one thread, as before: the check that both give the same
cloth (`Cloth.UntangleLookMissesNoEdge`). In the
stress scene that took untangling from 2.95 to 0.89 ms an update on
average and the pass's worst update from 26 to 10 ms (cloud VM, 4
threads); the nets scene's pass went from 1.79 to 0.83 ms.

Layers that cross again as soon as the sub-steps stop (a shirt's armpit,
pinched between the arm and the side) used to get snapped back every half
second, which shook the whole shirt. Each time that happens, the sub-steps
now stay on twice as long, up to 32 s.

A body held still by `moveKinematic` (a game "moving" a mannequin's arm to
where it already is, every frame) is stopped rather than moved, so it and
the cloth on it can fall asleep. Moving it by zero woke everything it
touched, so a worn shirt woke the update after it fell asleep and flicked
its hem.

Wind works the same way. A cloth that is asleep wakes only when the
wind on it (times `ClothDesc::wind`) is stronger than calm damping allows
(`kCalmWind`), or has changed by more than 0.25 m/s (`kWindWake`) since it
fell asleep. Gusting wind changes on every update, and it used to wake every
cloth every frame. The Fabrics scene's sheltered drapes never slept, and
protection took 8.7 ms of a 9.3 ms physics step.

Once a cloth is nearly at rest with no wind on it, it loses a little speed
every update (calm damping), so it stops within a few seconds. A gust or a
hit lets it go at once. `tests/test_cloth_settle.cpp` measures all of
this: `KHY_SHIRT_FAST=1` prints where the shirt still moves, and
`KHY_SETTLE_WHERE=1` prints where an edge goes through.

### Worn cloth and cloth of the world

A worn cloth is skinned, free to swing, and has a back stop, like a cape on a runner. Its triangles' fronts face away from the body: that's the side Jolt's back stop pushes it to. Sometimes cloth of the world (a door curtain) gets between it and the body, for example into the gap a cape swings open behind the back. That cloth isn't kept there. It's let through to the outside, so the cape no longer carries it off. Before this, the curtain got carried 2.2 m; now it moves 0.9 m, and the runner's body alone pushes it about 0.6 m. A vertex counts as being between the worn cloth and the body for 20 updates after it last was (`kUnderWornUpdates`). During those updates, edge tests and untangle let it through too. This doesn't apply to hair (hair tucked under a cape stays there) or to two worn cloths (a shirt under a cape).

### Drawn smoother than simulated

`khy::clothSmooth()` draws every triangle as level x level small ones,
curved through its corners and their normals (curved PN triangles, Vlachos
et al. 2001). A cloth bending over a table's edge is then drawn as a round
fold instead of a crease between two big triangles, for no simulation
cost. Flat cloth stays flat, a convex fold bulges away from what it lies
over, and neighbours agree along their shared edges, so there are no
cracks. In the cloud, a 26 x 26 cloth takes 0.23 ms at level 2, and the
cloth demo's "Drawn smoothness" slider defaults to 2. A sewn garment is
drawn panel by panel (`ClothMesh::drawFrom`, `drawUvs`, `drawIndices`,
filled by `weldGarment`), so the texture doesn't smear along the seams.

### Clothes on a moving body

A skinned character is thousands of triangles that change shape every
frame, which Jolt can't move as one body. `khy/BodyProxies.h` fits a
capsule to each bone that moves enough of the skin (the axis the skin
spreads along, ends trimmed at 3%, the radius that covers 85% of it) and
moves them with the skeleton as kinematic, cloth-only bodies:

```cpp
auto proxies = khy::fitBodyProxies(model);   // once per body shape
khy::BodyProxyColliders colliders;
colliders.create(world, proxies, modelToWorld, skinMatrices);
// every fixed step, after the animation, before world.step(dt):
colliders.update(world, modelToWorld, skinMatrices, dt);
```

On MakeHuman's body that is 49 capsules for 163 bones (fingers, toes and
face bones are skipped: too few vertices or under 1.2 cm). A poncho
dropped on the shoulders still lies on them after a second, and no
vertex goes more than 4.8 mm into a capsule (`tests/test_body_proxies.cpp`).
Moving them costs a few microseconds a step. `BodyProxyOptions::inset`
shrinks them, so a tight garment can touch the skin without being pushed
off it.

### Skinned cloth with sub-steps (task 134)

Jolt moves a skinned cloth's skinned positions (a cape's collar, the
vertices at their max distance) from where they were to where
`setClothJoints` put them over one collision step's solver iterations.
With sub-steps on (layers being kept apart) that was all of it in the
first of six collision steps, at one iteration each: a whole update's
body motion in a sixth of the time, six times the speed, and the cape
was flung 19 to 25 cm in a frame each time the sub-steps came on (it
touched itself or the curtain). Kees saw it as "the cape twitches
often". `ClothSystem::skinBetween` now skins each collision step its
share of the way (rotation slerped). Measured on what is drawn, in the
torso's frame (`ClothLook.TheCapeDoesNotTwitch`, 20 s): the largest jump
in one frame 252 mm before, 97 mm now; p99 220 mm, now 65 mm. What is
left is the hem's corner snapping like a flag's, about once a lap.

### Table cloths that settle calmly, and the bed's gap (tasks 134, 134b)

- **Held drawn lifts.** A drawn lift off a table's edge used to rise
  13 mm at once every 10 to 40 frames and sink back slowly ("bubbles up
  and down", Kees's look check), and jump 1 to 2 cm as the cloth fell
  asleep. Now, while a cloth is being helped to rest (`calm`, not in
  wind), a lift is kept 90 updates after it was last needed, and kept as
  the cloth falls asleep: after the landing nothing moves more than
  0.3 mm a frame (`ClothLook.TheTableclothsSettleCalmly`). In wind it
  sinks back as before: held there, a lift pointing the way it was needed
  a moment ago let a table's edge show through one more triangle
  (`Cloth.AwakeInWindNoTableEdgeShowsThrough`). `KHY_CLOTH_LIFT_HOLD=1`
  holds always, `=0` never (as before task 134b).
- **The bed's gap** is drawn away, not simulated away: sheets are drawn
  with their thickness ("Drawn with thickness" below). The earlier trial
  `Settings::clothRestDrawn` / `KHY_CLOTH_REST_DRAWN=1` (drawn layers laid
  onto what they rest on: 1.5 mm, but where layers fold the drawn ones
  cross, 522 edges in a bed) stays off.

### The bed: landings and solid edges

Two last kinds of clipping showed on the demo's bed (wool blanket, silk
sheet, denim throw), both now gone. Measured in a copy of the bed with
six different landings of the throw, counting edges through triangles and
triangles into the mattress and pillows once it has all settled:

| | Before | Now |
| --- | --- | --- |
| Edges of one cover through another | 402 | 0 |
| Triangles into the mattress or a pillow | about 30 per landing, up to 5 mm deep | 0 |

- **A landing through the sheet.** The pass pushes touching pairs apart,
  and one push can move an edge through another pair's triangle. Nothing
  looked again, so the throw landing on the silk left hundreds of edges
  through it for good. Now a pass that undid nothing is followed by one
  that only looks for crossings among the vertices it moved.
- **A solid's edge through a cover.** Jolt keeps each vertex a thickness
  off a solid, not the triangles between them, so a mattress edge or a
  pillow corner pokes up through a triangle whose vertices sit on either
  side of it. As a Full cloth goes to sleep, the triangles resting across
  a solid's edge or corner are tested against it (Jolt's exact test, as
  for vertices) and lifted a thickness clear; the pass then keeps the
  cloth over them out of the way. It is done once, at sleep: done every
  step, the solver pulls the cloth back taut over the edge each time,
  and the cover loses its grip and creeps off the bed. While a cover
  moves, a solid's edge can still show through it by a few millimetres.

### Nothing through for good: the fail-safe (task 134b)

A second throw landing on a throw that had not settled yet went through
the layers under it and stayed there (1,800 to 2,400 edges through, never
clean again). The passes undo crossings pair after pair, at most four
times a step; in a stack being hit, a pair put back pushes the next layer
through, the passes run out with crossings left, and the clamp after the
passes (no vertex moved further than a few thicknesses) can leave some
too. The next step's pass then sees those layers on their new side and
keeps them there.

Now, after the passes and the clamp, the threads look at every pair once
more: is it crossed now (through since the last pass)? The vertices of
every crossed pair go back to where they were at the last pass, when
nothing was crossed, and the look runs again until it finds nothing: each
round only adds vertices put back, and a pair with all its vertices back
can't be crossed, so it always ends. The vertices put back together (joined
through crossed pairs) then move on as one, with their mass-weighted mean
velocity, so they don't come straight back (an inelastic collision).
Vertices `untangle()` just put back to their neighbours' side are left
alone where they went through their own cloth: on purpose. When the passes ended with one that
found nothing crossed and nothing moved after it, the look is skipped: the
fail-safe costs nothing in a scene with nothing to fix (the Bed's pass
time is the same with it on or off).

The idea is the "rigid impact zones" fail-safe of Provot (1997) and
Bridson, Fedkiw and Anderson (2002), simpler (back to the last safe
positions instead of a rigid motion); that a state with nothing crossed
stays so when no vertex moves past a safe bound is the guarantee of Wu,
Kim and Wang (2020) and of Offset Geometric Contact (Chen et al. 2025),
here with a bound of zero for the vertices that need one.
`ClothStats::failSafe` counts the vertices put back last step.
`KHY_CLOTH_FAIL_SAFE=0` turns it off.

In the 14 review scenes kept from PF3 (things arriving on layers at rest,
`perf/pf3/review-scenarios.cpp` in the project files), most edges through
at any moment, off and on:

| Scene | Off | On |
| --- | --- | --- |
| Second throw (denim, 1 m, 6 timings) | 2,050 (1,160 left at the end) | 0 |
| A heap of four throws | 1,590 (1,008 left) | 0 |
| Wind 2.5 m/s on layers | 50 | 20 |
| 20 kg box dragged over three layers | 2,308 (4,998 left) | 1,730 (3,590 left) |
| Ball through layers, slope, pinches | the same | the same |

The box is what is left: Jolt's soft solver is constraint-based, and at a
mass ratio of thousands to one (a box on grams of cloth) such solvers
converge slowly (Macklin et al. 2020, "Primal/Dual Descent Methods for
Dynamics"), so the box crushes the layers into each other step after step.
A fix belongs with the contact between cloth and heavy solids, not here.

### The fail-safe and worn cloth (task 134b, round 2)

On soucouyant the first fail-safe brought back the cape's twitch
(`ClothLook.TheCapeDoesNotTwitch`: worst 184 mm against 96 with it off).
When the hem folded over itself, or the cape went through a curtain, its
vertices were put back where they were a step ago in the world, while the
runner had moved on: left behind a whole step's move at once. Now:

- **A worn cloth goes back where it was on the body:** where it was,
  moved as its first joint moved over that collision step
  (`blendPose`, the same blend `skinBetween()` skins with). Cloth of the
  world it went through goes back with it, moved the same way: pushed
  aside, as a body pushes a curtain. Only where that is still crossed is
  it put back where it was in the world. In its group's velocity a worn
  vertex counts 50 times its mass (the body drives it).
  `KHY_CLOTH_FAIL_SAFE_WORN=0` treats it as any other cloth.
- **Back a quarter of the way at a time:** each round puts a crossed
  vertex a quarter further back, so it goes back only as far as it takes
  (as a time of impact would), not all the way at once: a hem that stops
  dead for a frame jerks. `KHY_CLOTH_FAIL_SAFE_HALF=0`: all the way at once.

Cape (cloud, 9 winds from 0.3 to 2.5): worst 76 to 121 mm, as with the
fail-safe off (94 to 128); 40 s runs within 10 % of it off.

A harder heap (`Cloth.AHeapOfThrowsLandingTogetherStaysApart`: four throws
a tenth of a second apart) found two ways through for good, also before:

- `untangle()` looks at one cloth at a time and put a vertex back through
  the next cloth; the fail-safe left it, as a move made on purpose. Now it
  leaves only what went through its own cloth (14 edges to 6).
- An edge crossing another near that edge's end is left to the end's
  vertex against triangle test, but a vertex that can't move (pinned, or
  its cloth asleep) has none. Now such an end counts in the edges' test
  (`KHY_CLOTH_EDGE_ENDS=0`: as before). 6 edges to 0.

In the review scenes, round 2 against the fail-safe off: second throw 0
(off 2,132), heap 0 (1,510), wind 2.5 m/s 20 (1,398), box 1,620 (2,358),
slope 196 at worst (86) and 0 at the end, pinches and the rest the same.
The ball dropped through layers leaves about 1,000 edges through at the
end, with and without the fail-safe and before round 2 on the same base:
still open.

### Drawn with thickness (task 134b)

The solver keeps layers at least 0.8 of the thicker one's thickness apart
(the rest band) and a thickness off solids. Drawn as surfaces with no
thickness, that showed as daylight between a bed's layers (12.8 mm between
the wool blanket and the silk sheet). Now the cloth demo draws every sheet
as a thin slab: its front `khy::kClothShellShare` (0.4) times its
thickness out along the normals, its back as far in, and the open border
closed by a strip (`khy::clothBorder`, found once per mesh, and
`khy::clothShell`, after the smoothing). Two layers' slabs never meet: no
point moves more than its own share, and two layers' shares add up to at
most the gap the solver keeps. Between the blanket and the sheet, 4.8 mm
is left (`ClothLook.SheetsAreDrawnAsSlabsThatDontMeet`), and a table's
edge just under a sheet hides inside the slab. Nothing simulated changes;
the cost is twice the drawn vertices. Garments are drawn as before (worn
over a body, a slab's back would sink into it). `KHY_CLOTH_SHELL=0` draws
the sheets as surfaces again.

## Making clothes

`khy/Garment.h` makes clothes the way a tailor does: flat panels cut to
an outline, placed round the body, and seams that say which edge is sewn
to which. The ideas follow GarmentCode (Korosteleva and Sorkine-Hornung
2023, MIT). Nobody has to draw a pattern: a template is cut to a body and
shaped with four knobs.

```cpp
#include "khy/Garment.h"

khy::GarmentStyle style;          // what a non-tailor changes (m)
style.ease = 0.08f;               // room round the body (0 skin tight)
style.sleeve = 0.45f;             // past the shoulder joint: 0.24 short, 0.5 long
style.length = 0.15f;             // past the hips (negative: cropped)
style.neckline = 0.35f;           // the front neckline's dip
khy::GarmentPattern p = khy::garmentTemplate("tshirt", khy::measureBody(model, skin), style);
khy::GarmentBuild g = khy::buildGarment(p);          // panels cut into even triangles
std::vector<glm::vec3> sewn = khy::sewGarment(world, g); // body colliders already in `world`
khy::ClothDesc d;
d.mesh = khy::weldGarment(g, sewn);                   // one mesh, rest pose = the sewn shape
khy::skinGarment(d, model, khy::dressingPose(model)); // follows the bones
d.protection = khy::ClothProtection::Full;
world.addCloth(d);
```

`measureBody()` and `dressingPose()` read MakeHuman bodies and Quaternius UBC/UAL bodies alike (G712): bones are
matched by their common name (`upperarm01.L` and `upperarm_l` are the same arm), and the measures are taken in the
body's own frame, since UBC/UAL bodies face -Z where MakeHuman faces +Z.

- **Cutting.** `buildGarment()` fills each panel with nearly equilateral
  triangles (a lattice inside, Delaunay at the edges) and gives the two
  edges of every seam the same number of vertices, so they sew vertex to
  vertex. Edges can curve (a neckline, an armhole). Mistakes in a pattern
  (a missing panel, a seam on an edge that isn't there) land in
  `problems` and are left out, never a crash.
- **Sewing.** Each stitch is a zero-length edge whose rest length starts
  at the gap and is drawn shut (`RigidWorld::setClothSewing`), shoulders
  first, down to the hem. The cloth is weightless and heavily damped
  while it sews, as a dummy holds the pieces: without the damping a 1 %
  pull per step moved panels 31 cm and the shirt crumpled. It holds shut
  a moment, then the seams are welded before gravity comes on, so the
  weight can't pull them open again (long shirts opened up to 18 mm
  before). `GarmentSewing` does the same a step at a time, to watch.
  When shoulders first leaves a stitch open (a sleeve caught under a thin
  arm), `sewGarment()` sews it again with every seam at once and keeps the
  tighter one (`SewOptions::retryAllAtOnce`). A garment nothing holds up
  in the settle (shorts, a skirt, not skinned yet) has its waistband
  pinned where it was sewn once it starts to fall (`holdIfFalls`).
- **Wearing.** `skinGarment()` ties each vertex to the bones nearest it
  in the dressing pose (arms straight out), free to swing a few
  centimetres; with full protection the shirt follows the arms down on a
  MakeHuman body at most 0.8 mm into it (tests/test_garment.cpp).
- **Layers.** `coveredTriangles()` finds what an outer garment hides of
  the layer under it (the body, or a shirt under a jacket): a triangle is
  hidden when rays out of its corners and middle meet the outer garment
  within a few centimetres. Leave those out of the under layer's drawing
  (`withoutTriangles()`) and it can't poke through when both move.
- **How it is worn.** Each pattern carries its `wear` (G715): its
  `layer` (0 next to the skin, 1 a shirt or shorts, 2 a jacket, 3 a coat),
  `ease` and `backDepth` (how far behind the back the back panel is laid
  before sewing), saved in its file. `garmentStyleForLayer()` gives a
  template a layer's usual room; `dressingOrder()` sews an outfit inner
  layers first.
- **Patterns as files.** `garmentPatternToJson()` and
  `garmentPatternFromJson()`: the editor's files and a mod's garments.
- **Templates:** `tshirt`, `skirt`, `tube` (a sleeve, a scarf).

The cloth demo's Tailor scene (7) shows it: the shirt sewn on a
mannequin, then worn while the arms go down and up, with the knobs and
the fabric in the panel. A worn shirt is about 1,400 vertices; with full
protection and the sleeves pressed to the sides it is the costliest cloth
in the demo (see "What it costs"), Basic is the cheap setting.

## What it costs

### Where the time goes

Every update's cloth and hair time comes in parts (`khy::ClothStepParts`,
`RigidWorld::lastClothParts()`), each a part of the benchmark report
(`Cloth: narrow`, docs/PROFILING.md) and, all but `solve`, a profiler
zone (`Cloth.narrow`; broad, search and narrow sit inside
`Cloth.protect`):

| Part | What |
| --- | --- |
| `solve` | the rest of Jolt's update: its soft-body solve, and the world's rigid bodies with it (Jolt times neither apart; 0 with no cloth awake) |
| `air` | wind and air drag on every awake cloth |
| `hair` | hair as a whole (volume, cohesion, its head) |
| `setup` | the protection pass reading the cloths from Jolt |
| `broad` | patches, swept bounds, the triangles' grid |
| `search` | vertex-triangle and edge-edge pairs (CPU or GPU) |
| `narrow` | the pairs tested and pushed apart, pass after pass |
| `untangle` | cloth already through cloth, put back (every 4th update) |
| `after` | clamps, settling, sleep, the cloths written back to Jolt |
| `corners` | triangles lifted off solids' corners |

`KHY_CLOTH_TIMING=1` logs each part's mean and worst every 60 updates
(`=N`: every N), with sub-steps (and how many updates took the rest
count), crossings undone, searches and pairs, and the worst update's own
parts:

```
[Cloth] timing over 60 updates (ms mean/max): pass 12.19/54.83; broad 1.57/... search 4.88/... narrow 4.88/...; sub-steps 4.1 (38 updates at the rest count), crossings undone 2, searches ...
```

A window in which every cloth and hair slept is not logged, so average
over the updates run, not over the lines.

A speed-up that must not change the look is checked with the demo's
`KHY_CLOTH_CHECKSUM=60`: a hash of every cloth and hair vertex every 60
steps. The same seed and the same hashes mean the same simulation, bit for
bit. Configure both builds with `-DKHY_CLOTH_STRICT_FP=ON` for that check
(`src/ClothSystem.cpp` with `-ffp-contract=off`): with FMA on, the
compiler fuses multiply-adds wherever it likes, so moving code around
changes the last bit of a few results even when the arithmetic is the
same, and cloth being chaotic, the hashes part ways within a second.

`khy_bench --filter cloth_` (one thread, the solver's 6 sub-steps, 60 steps a
second; this sandbox's 4-core VM, so a desktop is faster; medians over 4 s):

| Case | Off | Basic | Full, clothSubsteps 1 | Full (default: 6) |
| --- | --- | --- | --- | --- |
| One 32 x 32 sheet over a ball (1,024 vertices) | 0.41 ms | 0.43 ms | 0.82 ms | 0.92 ms |
| One 64 x 64 blanket over a ball, piling on the floor (4,096 vertices) | | 1.4 ms | 10 ms (p95 19 ms) | 33 ms (p95 63 ms) |
| 16 sheets of 24 x 24 (9,216 vertices) | | 3.4 ms | 6.6 ms | 6.9 ms |
| A 32 x 32 wool cape on swinging shoulders in gusty wind | | 0.38 ms | 6.8 ms | 7.2 ms |

With the job system (the demo, 4 threads), every part of the pass that
isn't one pair after another (the triangles' shapes, the patches, the
bounds, the search for pairs) runs on every thread, on the pass's own
threads: they wait a moment for the next part instead of being woken for
each, which made the whole pass 8% faster than Jolt's jobs. The Fabrics
scene (12 cloths, 7,944 vertices) steps in about 6 ms (17 ms a step
averaged over its first 7 s, landings included, went to 13 ms), the
stress scene (16 sheets) in about 6 ms, and the bed's worst step, the
throw landing on the silk, went from 94 ms to 60 ms. The bed (3 layers,
3,624 vertices, all touching) is always undoing something, so it runs in
sub-steps all the time: about 2.9 times its cost with `clothSubsteps = 1`
(1.6 times with 2). `clothRestSubsteps` lets it take fewer once its layers
lie still ("Fewer sub-steps at rest").

The narrow passes after the first look on every thread first (task
134b): "would the real test change anything for this pair now?", writing
nothing. Then one thread runs the real test, in the old order, only for
pairs that said yes or that an earlier pair of the same pass moved. Any
other pair would see what its look saw, so the cloth is the same bit for
bit (`KHY_CLOTH_NARROW_LOOK=0` runs every pair on one thread, to check
that). In a settling bed one pair in 2,500 says yes in those passes; the
Bed's narrow stage got 16% faster on 4 cloud threads. The first pass gains
nothing from it (78% of its pairs see a vertex an earlier pair moved), and
letting those wait for the next pass made the wind and pinch scenes clip.
`khy_tests --gtest_also_run_disabled_tests --gtest_filter=ClothBench.*`
times the bed's pass without a window and prints a hash of where every
vertex ended up.

**The first pass in tiles (task 134c, off by default).** `KHY_CLOTH_TILES=1`
runs the first narrow pass on every thread: space is cut in cubes about
an edge and a half wide, coloured 3 x 3 x 3, and each pair goes to the cube
its first vertex is in (if its other vertices are in that cube or one next
to it; the few others run last, on one thread). Cubes of one colour are
three apart, so their pairs share no vertex and run at once, each cube's
pairs in their old order. The cloth is then the same with one thread as
with sixteen (`Cloth.TiledPassGivesTheSameBedOnAnyThreads`), but not the
old cloth bit for bit: the pairs are fixed in another order (Gauss-Seidel
in colours, as in "Vivace", Fratarcangeli, Tibaldo and Pellacini 2016,
with space cubes instead of a graph of the pairs). It stays off because
in the PF3 review scenes one second throw (denim from 1 m) kept 4 edges
through for good with it, none without; the other scenes came out the
same or with fewer edges through (a 20 kg box 1,620 -> 1,512 at worst, a
30 degree slope 196 -> 60). Its gain shows only on a desktop's cores: on
the cloud's 4 the bed's pass got no faster (the search there gains only a
third from 1 to 4 threads).

What was tried for the bed's landing in task 134c and dropped (all
measured with `ClothBench.DISABLED_Bed`, 4 cloud threads):

- **One search an update** for all its sub-steps, with a margin for how
  far each vertex can get (as in "Small Steps in Physics Simulation",
  Macklin et al. 2019), checked every pass and made again where anything
  got further. The cloth came out the same bit for bit, but the list held
  15 times the pairs a pass needs (everything moves during a landing), and
  the search stage went from 12.6 to 21-26 ms an update.
- **The look on the first pass too**, with a mark only where a pass really
  moved a vertex (not only its speed): the same cloth, but slower. 9% of
  the pairs say yes, and 69% share a vertex with one that moved.
- **Colouring the pairs** so no two of a colour share a vertex: a vertex
  is in 30 to 130 pairs, so 129 colours and more, each under 512 pairs:
  too small to share out.

Nearly all of Full's cost is finding which parts are near which (the
fixing itself is under 5%). What keeps that down:

- **Flat patches are skipped.** Each cloth is cut into patches of 32
  triangles. A patch, or two or three neighbouring ones together, whose
  normals all stay within 86 degrees of one direction for the whole step
  can't pass through itself (Volino and Magnenat-Thalmann 1994, Provot
  1997), so nothing in it is searched. A falling sheet or a gently curved
  cape costs almost nothing. Only small pieces are skipped this way: a
  scarf lying in a flat loop, end over start, has all its normals up and
  can still go through itself.
- **Only relative motion counts.** A vertex is compared with a triangle
  (and an edge with an edge) by how far it moved relative to it, so a
  cape swinging in one piece isn't treated as if every part could reach
  every other.
- **Grid cells as big as what's in them**, so cloth moving fast gets
  bigger cells. Nothing is left out of the search for moving fast.
- **Edges' bounds sit next to them in the grid**, so the edge search
  rejects most of a cell reading memory in a row (a third off the edge
  search in a heap). The same for triangles was measured slower.

What still costs: cloth that is really close to itself, like a blanket in
a heap or a cape flapping into folds. A light cape in strong wind costs up
to 20 times Basic. The search on the GPU (below) is for that.

### On the GPU

On a GPU with a queue for compute of its own (most desktop GPUs), the
search for pairs runs there. The CPU still builds the grid and does the
fixing; the GPU looks at every candidate pair at once, where the CPU goes
through dozens per vertex for each real pair in a heap. It gives the same
pairs as the CPU (sometimes one or two more, which the fixing then finds
aren't touching), so nothing about clipping changes.

The engine turns it on by itself (`RigidBodyModule`); a game with its own
`RigidWorld` does `world.setClothGpu(khy::ClothGpu::create(app.gpu()))`.
`create()` gives null where there is no such queue, and the CPU searches
as before. The CPU also takes over for a step whenever there are more pairs
than the GPU's buffers hold (they grow for the next one), and for as long
as it is the faster of the two: the pass times both and uses the faster.
The slower one is timed again after 64 searches; each time it is still
1.5 times slower or more, the wait doubles (up to 4,096 searches), and a
scene that doubles or halves in size starts over at 64 (task 134b: each
timing of a slower GPU was a spike in the frame). On a phone (Adreno 730) the GPU,
busy drawing, took 16.8 ms a search in the bed, more than the CPU.

| Variable | What |
| --- | --- |
| `KHY_CLOTH_GPU=0` | Search on the CPU only |
| `KHY_CLOTH_GPU=shared` | Use the graphics queue (a GPU with one queue; the search then waits for the frame) |
| `KHY_CLOTH_GPU_CHECK=1` | Search on both and log any difference (for testing; slow) |

`ClothGpu::stats()` gives searches done, searches left to the CPU, the
last one's time, both averages and which one searches; the demo's panel
shows them.

Rules of thumb:

- Full costs 2 to 4 times Basic for cloth lying or hanging, and up to 20
  times for cloth folding onto itself all the time (a flapping cape, a
  heap). A cloth lying alone costs little more than Basic.
- Heaps and layers pressed together cost up to 3 times more again while
  they run in sub-steps. `clothSubsteps` trades that against clipping;
  `clothRestSubsteps` is how many they take once they lie still.
- Cloth that stops moving falls asleep and costs almost nothing (it still
  stops other cloth as an obstacle). Under Full protection it sleeps once
  it has stayed put for a second (on average under 12 mm/s, no vertex
  over 6 cm/s, measured over half seconds), even while the pass keeps nudging
  layers resting on each other apart by a fraction of a millimetre, which
  Jolt's own sleep test never lets rest. The demo's bed, three covers
  down: 80 ms a step before, 0.1 ms once they sleep. A body landing on it
  wakes it; another cloth landing on it rests on it as on a solid.
- Vertex count matters most. A cape is fine at 16 x 20; a blanket at 32 x
  32; go higher only for a hero close-up.
- `lastClothMs()` is the engine's pass (air, protection); `lastStepMs()`
  the whole physics step. `lastClothPasses()` counts the cloths that pass
  worked on (0 while every cloth sleeps). `clothStats(id)` gives contacts
  and undone crossings per step.

## The demo

`./build/bin/demos/cloth_demo`, scenes 1 to 6 (or `KHY_CLOTH_SCENE`): fabrics,
bed, nets, cape, stress, hair. `P` (X on a controller) cycles Full, Basic
and Off so you can see and time the difference. See [demos/cloth_demo/README.md](../demos/cloth_demo/README.md).

## Hair

Hair is strands, not sheets, with its own page: [HAIR.md](HAIR.md).
